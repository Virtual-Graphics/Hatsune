import sys
import unittest

sys.path.insert(0, sys.argv.pop(1))
import slang_codegen as codegen


def block(size, field_type):
    field = {'name': 'data', 'type': field_type, 'binding': {'offset': 0, 'size': size}}
    layout = {'binding': {'size': size}, 'type': {'kind': 'struct', 'fields': [field]}}
    return {'binding': {'kind': 'pushConstantBuffer'}, 'type': {'elementVarLayout': layout}}


class Diagnostics(unittest.TestCase):
    def test_empty(self):
        self.assertIn('push_data_size = 0', codegen.push_layout([]))

    def test_unknown_types(self):
        for field in [{'kind': 'struct', 'name': 'BufferId', 'fields': []},
                      {'kind': 'scalar', 'scalarType': 'bool'}]:
            with self.assertRaisesRegex(ValueError, r'Params.data: unsupported Slang type'):
                codegen.push_layout([block(16, field)])

    def test_matrix_requires_unambiguous_storage(self):
        matrix = {'kind': 'matrix', 'elementType': {'kind': 'scalar', 'scalarType': 'float32'},
                  'rowCount': 2, 'columnCount': 3}
        with self.assertRaisesRegex(ValueError, 'missing SPIR-V matrix layout'):
            codegen.push_layout([block(24, matrix)])
        with self.assertRaisesRegex(ValueError, 'incompatible matrix stride'):
            codegen.push_layout([block(24, matrix)], {0: ('COLUMN_MAJOR', 12)})

    def test_array_stride(self):
        array = {'kind': 'array', 'elementType': {'kind': 'pointer', 'valueType': 'uint'}, 'uniformStride': 4, 'elementCount': 2}
        with self.assertRaisesRegex(ValueError, 'incompatible array stride'):
            codegen.push_layout([block(16, array)])

    def test_nested_struct(self):
        inner = {'kind': 'struct', 'name': 'Nested', 'fields': [
            {'name': 'addr', 'type': {'kind': 'pointer', 'valueType': 'uint'}, 'binding': {'size': 8, 'offset': 0}}]}
        data = block(16, inner)
        fields = data['type']['elementVarLayout']['type']['fields']
        fields[0]['binding']['size'] = 8
        fields.append({'name': 'other', 'type': inner, 'binding': {'size': 8, 'offset': 8}})
        self.assertEqual(codegen.push_layout([data]).count('struct Nested'), 1)
        fields[1]['type'] = dict(inner, fields=[dict(inner['fields'][0], name='different')])
        with self.assertRaisesRegex(ValueError, 'conflicting definitions'):
            codegen.push_layout([data])
        inner['fields'][0]['name'] = 'class'
        with self.assertRaisesRegex(ValueError, 'not a C\\+\\+ identifier'):
            codegen.push_layout([data])

    def test_no_reuse_of_nested_tail_padding(self):
        scalar = {'kind': 'scalar', 'scalarType': 'float32'}
        inner = {'kind': 'struct', 'name': 'Item', 'fields': [
            {'name': 'addr', 'type': {'kind': 'pointer', 'valueType': 'uint'}, 'binding': {'size': 8, 'offset': 0}},
            {'name': 'x', 'type': scalar, 'binding': {'size': 4, 'offset': 8}}]}
        data = block(16, inner)
        fields = data['type']['elementVarLayout']['type']['fields']
        fields[0]['binding']['size'] = 12
        fields.append({'name': 'y', 'type': scalar, 'binding': {'size': 4, 'offset': 12}})
        with self.assertRaisesRegex(ValueError, 'Params.y: incompatible C'):
            codegen.push_layout([data])

    def test_invalid_size(self):
        for size in [0, 3, 260]:
            with self.assertRaisesRegex(ValueError, 'push-data struct'):
                codegen.push_layout([block(size, {'kind': 'pointer', 'valueType': 'uint'})])

    def test_duplicate_blocks(self):
        with self.assertRaisesRegex(ValueError, 'at most one'):
            codegen.push_layout([block(8, {'kind': 'pointer', 'valueType': 'uint'})] * 2)

    def test_unmapped_descriptor(self):
        resource = {'name': 'unusedSet', 'binding': {'kind': 'descriptorTableSlot', 'index': 6, 'used': 1}}
        entry = {'name': 'draw', 'bindings': [resource]}
        with self.assertRaisesRegex(ValueError, 'outside the Hatsune heap'):
            codegen.layout_header('triangle', 'draw', {'entryPoints': [entry]})

    def test_invalid_spirv(self):
        with self.assertRaisesRegex(ValueError, 'invalid SPIR-V'):
            codegen.spirv_header('shader', b'not SPIR-V')


if __name__ == '__main__':
    unittest.main()

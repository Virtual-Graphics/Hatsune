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
        for field in [{'kind': 'matrix'}, {'kind': 'struct', 'name': 'BufferId', 'fields': []},
                      {'kind': 'scalar', 'scalarType': 'bool'}]:
            with self.assertRaisesRegex(ValueError, r'Params.data: unsupported Slang type'):
                codegen.push_layout([block(16, field)])

    def test_invalid_size(self):
        for size in [0, 3, 260]:
            with self.assertRaisesRegex(ValueError, 'push-data struct'):
                codegen.push_layout([block(size, {'kind': 'pointer'})])

    def test_duplicate_blocks(self):
        with self.assertRaisesRegex(ValueError, 'at most one'):
            codegen.push_layout([block(8, {'kind': 'pointer'})] * 2)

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

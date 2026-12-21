"""Generate checked C++ buffer or push-data layouts and an optional embedded Slang shader."""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
import struct


SCALARS = {
    'uint32': 'std::uint32_t', 'int32': 'std::int32_t', 'float32': 'float',
    'uint64': 'std::uint64_t', 'int64': 'std::int64_t', 'float64': 'double',
}
RESOURCE_IDS = {'BufferId', 'ImageViewId', 'SamplerId', 'TlasId'}


CPP_KEYWORDS = set('''alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t
char16_t char32_t class compl concept const consteval constexpr constinit const_cast continue co_await
co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern false
float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or
or_eq private protected public register reinterpret_cast requires return short signed sizeof static
static_assert static_cast struct switch template this thread_local throw true try typedef typeid typename
union unsigned using virtual void volatile wchar_t while xor xor_eq'''.split())


def identifier(name):
    if (not re.fullmatch(r'[a-zA-Z_][a-zA-Z_0-9]*', name) or name in CPP_KEYWORDS
            or '__' in name or re.match(r'_[A-Z]', name)):
        raise ValueError(f'not a C++ identifier: {name!r}')
    return name


class SpirvLayouts:
    """Find layout roots from storage classes and bindings, never from debug names."""
    def __init__(self, binary):
        if len(binary) < 20 or len(binary) % 4 or binary[:4] != b'\x03\x02\x23\x07':
            raise ValueError('invalid SPIR-V module')
        words = struct.unpack(f'<{len(binary) // 4}I', binary)
        self.structs, self.arrays, self.runtime_arrays = {}, {}, {}
        self.decorations, self.members = {}, {}
        self.push = None
        self.buffers = {}
        pointers = {}
        pos = 5
        while pos < len(words):
            length, op = divmod(words[pos], 65536)
            if not length or pos + length > len(words):
                raise ValueError('invalid SPIR-V instruction length')
            args = words[pos + 1:pos + length]
            pos += length
            if op == 28:  # OpTypeArray
                self.arrays[args[0]] = args[1]
            elif op == 29:  # OpTypeRuntimeArray
                self.runtime_arrays[args[0]] = args[1]
            elif op == 30:  # OpTypeStruct
                self.structs[args[0]] = args[1:]
            elif op == 32:  # OpTypePointer
                pointers[args[0]] = args[2]
            elif op == 59:  # OpVariable
                if args[2] == 9:  # PushConstant
                    self.push = pointers[args[0]]
                elif args[2] == 12:  # StorageBuffer
                    self.buffers[args[1]] = pointers[args[0]]
            elif op == 71:  # OpDecorate
                self.decorations.setdefault(args[0], {})[args[1]] = args[2:]
            elif op == 72:  # OpMemberDecorate
                self.members.setdefault(args[:2], {})[args[2]] = args[3:]

    def record(self, binding, name):
        blocks = [block for var, block in self.buffers.items()
                  if self.decorations.get(var, {}).get(34) == (15,)  # DescriptorSet
                  and self.decorations[var].get(33) == (binding,)]  # Binding
        if len(blocks) != 1 or len(self.structs.get(blocks[0], ())) != 1:
            raise ValueError(f'{name}: missing or ambiguous SPIR-V storage buffer at binding {binding}')
        array = self.structs[blocks[0]][0]
        stride = self.decorations.get(array, {}).get(6)  # ArrayStride
        if array not in self.runtime_arrays or not stride or self.members.get((blocks[0], 0), {}).get(35) != (0,):
            raise ValueError(f'{name}: expected a runtime array at offset zero with an explicit stride')
        return self.runtime_arrays[array], stride[0]

    def matrices(self, root):
        # Index by byte offset of element zero. Slang wraps arrays in structs and
        # transposes SPIR-V matrices: RowMajor denotes column-major Slang storage.
        layouts = {}

        def visit(type_id, base):
            if type_id in self.arrays:
                visit(self.arrays[type_id], base)
            for index, member in enumerate(self.structs.get(type_id, ())):
                info = self.members.get((type_id, index), {})
                if 35 not in info:  # Offset
                    continue
                offset = base + info[35][0]
                if 7 in info:  # MatrixStride
                    if (4 in info) == (5 in info) or offset in layouts:
                        raise ValueError(f'ambiguous matrix decoration at byte {offset}')
                    layouts[offset] = ('COLUMN_MAJOR' if 4 in info else 'ROW_MAJOR', info[7][0])
                visit(member, offset)

        visit(root, 0)
        return layouts


def align_up(size, alignment):
    return (size + alignment - 1) // alignment * alignment


@dataclass(frozen=True)
class Layout:
    cpp: str
    size: int  # Slang excludes tail padding, including on the last array element.
    alignment: int

    @property
    def stride(self):
        return align_up(self.size, self.alignment)


class Generator:
    def __init__(self, matrices):
        self.matrices = matrices
        self.declarations = {}
        self.active = set()

    def field_type(self, t, path, offset):
        kind = t['kind']
        if kind == 'scalar' and t['scalarType'] in SCALARS:
            size = 8 if t['scalarType'].endswith('64') else 4
            return Layout(SCALARS[t['scalarType']], size, size)
        if kind == 'pointer':
            return Layout('::hatsune::DeviceAddress', 8, 8)
        if kind == 'struct':
            name = identifier(t['name'])
            if name in RESOURCE_IDS:
                # Slang JSON omits namespaces. Require the exact ID representation.
                fields = t['fields']
                if (len(fields) != 1 or fields[0]['name'] != 'value'
                        or fields[0]['type'].get('scalarType') != 'uint64'
                        or fields[0]['binding']['offset'] != 0 or fields[0]['binding']['size'] != 8):
                    raise ValueError(f'{path}: unsupported Slang type: {name}')
                return Layout(f'::hatsune::{name}', 8, 8)
            if name in {'Params', 'shader_info', 'spirv', 'reflected_size', 'push_data_size',
                        'source_entry', 'heap_bindings', 'thread_group_size', 'push_layout', 'std'}:
                raise ValueError(f'{path}: reserved generated name {name}')
            return self.structure(t, name, path, offset)
        if kind in ('vector', 'array') and t['elementCount'] > 0:
            count = t['elementCount']
            element = self.field_type(t['elementType'], path + '[]', offset)
            if kind == 'array' and t.get('uniformStride') != element.stride:
                raise ValueError(f'{path}: incompatible array stride, expected {element.stride}')
            return Layout(f'std::array<{element.cpp}, {count}>',
                          (count - 1) * element.stride + element.size, element.alignment)
        if kind == 'matrix':
            if offset not in self.matrices:
                raise ValueError(f'{path}: missing SPIR-V matrix layout at byte {offset}')
            order, stride = self.matrices[offset]
            rows, cols = t['rowCount'], t['columnCount']
            element = self.field_type(t['elementType'], path, offset)
            if not (rows > 0 and cols > 0 and stride == element.size * (rows if order == 'COLUMN_MAJOR' else cols)):
                raise ValueError(f'{path}: incompatible matrix stride {stride}')
            cpp = f'::hatsune::ShaderMatrix<{element.cpp}, {rows}, {cols}, ::hatsune::MatrixLayout::{order}>'
            return Layout(cpp, rows * cols * element.size, element.alignment)
        raise ValueError(f"{path}: unsupported Slang type: {t.get('name', t.get('scalarType', kind))}")

    def structure(self, t, name, path, base):
        if name in self.active or not t['fields']:
            raise ValueError(f'{path}: recursive or empty struct {name}')
        self.active.add(name)
        lines = [f'    struct {name}', '    {']
        checks = []
        names = set()
        end, used, alignment = 0, 0, 1
        for field in t['fields']:
            member = identifier(field['name'])
            where = f'{path}.{member}'
            if member in names or member == name:
                raise ValueError(f'{where}: conflicting member name')
            names.add(member)
            binding = field['binding']
            offset = binding['offset']
            layout = self.field_type(field['type'], where, base + offset)
            if offset != align_up(end, layout.alignment) or binding['size'] != layout.size:
                raise ValueError(f'{where}: incompatible C++ offset or size (including nested tail padding)')
            if field['type']['kind'] == 'array' and binding.get('elementStride') != field['type']['uniformStride']:
                raise ValueError(f'{where}: inconsistent array stride')
            lines.append(f'        {layout.cpp} {member}{{}};')
            checks.extend([
                f'    static_assert(offsetof({name}, {member}) == {offset});',
                f'    static_assert(sizeof({name}::{member}) == {layout.stride});',
            ])
            used = offset + layout.size
            end = offset + layout.stride
            alignment = max(alignment, layout.alignment)
        result = Layout(name, used, alignment)
        lines.extend(['    };',
                      f'    static_assert(std::is_standard_layout_v<{name}> && std::is_trivially_copyable_v<{name}>);',
                      f'    static_assert(sizeof({name}) == {result.stride} && alignof({name}) == {alignment});', *checks])
        self.active.remove(name)
        if self.declarations.setdefault(name, lines) != lines:
            raise ValueError(f'{path}: conflicting definitions of {name}')
        return result


def describe_push_type(t, matrices, path, offset, size):
    """The same field records as the runtime Slang reflection visitor.

    Arrays are described structurally, independent of Slang's spelling of nested
    dimensions. Pointer pointees are type names, never recursively traversed.
    """
    kind = t['kind']
    scalars = {'uint32': 'uint', 'int32': 'int', 'float32': 'float',
               'uint64': 'uint64_t', 'int64': 'int64_t', 'float64': 'double'}
    suffix = ''
    if kind == 'struct':
        name = t.get('name', 'Params')
        if name in RESOURCE_IDS:
            name = 'hatsune.' + name
        for field in t['fields']:
            binding = field['binding']
            suffix += describe_push_type(field['type'], matrices, path + '.' + field['name'],
                                         offset + binding['offset'], binding['size'])
    elif kind == 'array':
        name = 'array'
        count, stride = t['elementCount'], t['uniformStride']
        suffix = f'[{count} stride={stride}]'
        suffix += describe_push_type(t['elementType'], matrices, path + '[]', offset,
                                     size - (count - 1) * stride)
    elif kind == 'pointer':
        name = f"Ptr<{t['valueType']}, Access.ReadWrite, AddressSpace.Device, DefaultDataLayout>"
    elif kind == 'scalar':
        name = scalars[t['scalarType']]
    elif kind == 'vector':
        name = f"vector<{scalars[t['elementType']['scalarType']]},{t['elementCount']}>"
    elif kind == 'matrix':
        rows, cols = t['rowCount'], t['columnCount']
        name = f"matrix<{scalars[t['elementType']['scalarType']]},{rows},{cols}>"
        suffix = f'[{rows}x{cols} {matrices[offset][0].lower()}]'
    else:
        raise ValueError(f'{path}: unsupported layout type {kind}')
    return f'\n{path}@{offset}: {name}({size}B){suffix}'


def push_layout(parameters, matrices=None):
    blocks = [p for p in parameters if p.get('binding', {}).get('kind') == 'pushConstantBuffer']
    if not blocks:
        return '    inline constexpr std::uint32_t push_data_size = 0;\n    inline constexpr char push_layout[] = "";'
    if len(blocks) != 1:
        raise ValueError('expected at most one push-data block')
    element = blocks[0]['type']['elementVarLayout']
    size = element['binding']['size']
    if element['type']['kind'] != 'struct' or not 0 < size <= 256 or size % 4:
        raise ValueError(f'expected a push-data struct with a 4-byte multiple size in [4, 256], got {size}')
    generator = Generator(matrices or {})
    params = generator.structure(element['type'], 'Params', 'Params', 0)
    if params.size != size:
        raise ValueError(f'Params: inconsistent reflected size {size}, expected {params.size}')
    descriptor = describe_push_type(element['type'], generator.matrices, 'Params', 0, size)
    lines = [line for declaration in generator.declarations.values() for line in declaration]
    lines.append(f'    inline constexpr char push_layout[] = {json.dumps(descriptor)};')
    lines.extend([
        f'    inline constexpr std::uint32_t reflected_size = {size};',
        '    inline constexpr std::uint32_t push_data_size = sizeof(Params);',
        '    static_assert(push_data_size <= ::hatsune::MAX_PUSH_DATA_SIZE);',
    ])
    return '\n'.join(lines)


def types_header(name, names, reflection, module):
    """Emit storage records only. Pointer targets are exported separately, by name."""
    if not names or len(names) != len(set(names)):
        raise ValueError('expected a nonempty list of unique types')
    generator = Generator({})
    for index, record in enumerate(names):
        identifier(record)
        matches = [p for p in reflection['parameters'] if p['name'] == f'hatsuneExport{index}']
        if len(matches) != 1:
            raise ValueError(f'{record}: missing or ambiguous Slang buffer reflection')
        binding, buffer = matches[0]['binding'], matches[0]['type']
        element = buffer.get('resultType', {})
        if (binding.get('kind') != 'descriptorTableSlot' or binding.get('space') != 15 or binding.get('index') != index
                or buffer.get('baseShape') != 'structuredBuffer' or element.get('kind') != 'struct'
                or element.get('name') != record or record in RESOURCE_IDS):
            raise ValueError(f'{record}: expected a named Slang struct at export binding {index}')
        root, stride = module.record(index, record)
        offsets = [module.members.get((root, i), {}).get(35) for i in range(len(module.structs[root]))]
        if offsets != [(f['binding']['offset'],) for f in element['fields']]:
            raise ValueError(f'{record}: inconsistent SPIR-V buffer member offsets')
        generator.matrices = module.matrices(root)
        layout = generator.structure(element, record, record, 0)
        if stride != layout.stride:
            raise ValueError(f'{record}: SPIR-V buffer stride {stride} differs from C++ stride {layout.stride}')
    declarations = '\n'.join(line for decl in generator.declarations.values() for line in decl)
    return header(name, declarations)


def layout_header(name, entry, reflection, matrices=None):
    entries = reflection['entryPoints']
    if len(entries) != 1 or entries[0]['name'] != entry:
        raise ValueError(f'expected a single entry point named {entry}')
    info = entries[0]
    slots = set()
    for resource in info.get('bindings', []):
        binding = resource['binding']
        if binding['kind'] == 'descriptorTableSlot' and binding.get('used'):
            if binding.get('space', 0) != 0 or not 0 <= binding['index'] <= 5:
                raise ValueError(f"{resource['name']}: binding outside the Hatsune heap mapping")
            slots.add(binding['index'])
    bindings = ', '.join(map(str, sorted(slots)))
    groups = ''
    if 'threadGroupSize' in info:
        xyz = ', '.join(map(str, info['threadGroupSize']))
        groups = f'    inline constexpr std::array<std::uint32_t, 3> thread_group_size{{{xyz}}};\n'
    return header(name, f'''    inline constexpr char source_entry[] = "{identifier(entry)}";
    inline constexpr std::array<std::uint32_t, {len(slots)}> heap_bindings{{{bindings}}};
{groups}{push_layout(reflection.get('parameters', []), matrices)}''')


def header(name, body):
    return f'''// Generated from Slang reflection. Do not edit.
#pragma once
#include <hatsune/hatsune.hpp>
#include <hatsune/shader_matrix.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace hatsune::shaders::{identifier(name)}
{{
{body}
}}
'''


def spirv_header(name, binary):
    if len(binary) < 20 or len(binary) % 4 or binary[:4] != b'\x03\x02\x23\x07':
        raise ValueError('invalid SPIR-V module')
    words = [f'0x{word:08x}u' for word, in struct.iter_unpack('<I', binary)]
    rows = '\n'.join('        ' + ', '.join(words[i:i+8]) + ',' for i in range(0, len(words), 8))
    return f'''// Generated from Slang SPIR-V. Do not edit.
#pragma once
#include "{name}.hpp"

namespace hatsune::shaders::{name}
{{
    inline constexpr std::array<std::uint32_t, {len(words)}> spirv{{
{rows}
    }};
    inline auto shader_info() -> ::hatsune::ShaderInfo
    {{
        // Slang emits the SPIR-V entry as main, not the source entry name.
        return {{.byte_code = spirv.data(), .byte_code_size = {len(words)}, .entry_point = "main"}};
    }}
}}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('entry', nargs='?')
    mode.add_argument('--types', nargs='+')
    args = parser.parse_args()
    base = args.base
    try:
        reflection = json.loads(base.with_suffix('.json').read_text(encoding='utf-8'))
        binary = base.with_suffix('.spv').read_bytes()
        module = SpirvLayouts(binary)
        if args.types:
            layout = types_header(base.name, args.types, reflection, module)
        else:
            layout = layout_header(base.name, args.entry, reflection, module.matrices(module.push))
            base.with_suffix('.spv.hpp').write_text(spirv_header(base.name, binary), encoding='utf-8')
        base.with_suffix('.hpp').write_text(layout, encoding='utf-8')
    except (OSError, ValueError, TypeError, KeyError, IndexError) as error:
        parser.error(f'{base.name} ({args.entry or args.types}): {error}')


if __name__ == '__main__':
    main()

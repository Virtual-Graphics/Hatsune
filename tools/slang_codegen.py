"""Generate a checked C++ push-data layout and an optional embedded Slang shader."""

import argparse
import json
from pathlib import Path
import re
import struct


SCALARS = {
    'uint32': 'std::uint32_t', 'int32': 'std::int32_t', 'float32': 'float',
    'uint64': 'std::uint64_t', 'int64': 'std::int64_t', 'float64': 'double',
}
RESOURCE_IDS = {'BufferId', 'ImageViewId', 'SamplerId', 'TlasId'}


def identifier(name):
    if not re.fullmatch(r'[a-zA-Z_][a-zA-Z_0-9]*', name):
        raise ValueError(f'not a C++ identifier: {name!r}')
    return name


def cpp_type(t):
    kind = t['kind']
    if kind == 'scalar' and t['scalarType'] in SCALARS:
        return SCALARS[t['scalarType']]
    if kind == 'pointer':
        return '::hatsune::DeviceAddress'
    if kind == 'struct' and t.get('name') in RESOURCE_IDS:
        # Slang JSON omits the namespace. Do not mistake an unrelated struct
        # with the same short name for a Hatsune ID.
        fields = t['fields']
        if (len(fields) == 1 and fields[0]['name'] == 'value'
                and fields[0]['type'].get('scalarType') == 'uint64'):
            return f"::hatsune::{t['name']}"
    if kind in ('vector', 'array') and t['elementCount'] > 0:
        return f"std::array<{cpp_type(t['elementType'])}, {t['elementCount']}>"
    raise ValueError(f"unsupported Slang type: {t.get('name', t.get('scalarType', kind))}")


def push_layout(parameters):
    blocks = [p for p in parameters if p.get('binding', {}).get('kind') == 'pushConstantBuffer']
    if not blocks:
        return '    inline constexpr std::uint32_t push_data_size = 0;'
    if len(blocks) != 1:
        raise ValueError('expected at most one push-data block')
    element = blocks[0]['type']['elementVarLayout']
    size = element['binding']['size']
    if element['type']['kind'] != 'struct' or not 0 < size <= 256 or size % 4:
        raise ValueError(f'expected a push-data struct with a 4-byte multiple size in [4, 256], got {size}')
    lines = ['    struct Params', '    {']
    checks = []
    for field in element['type']['fields']:
        name = identifier(field['name'])
        binding = field['binding']
        try:
            field_type = cpp_type(field['type'])
        except ValueError as error:
            raise ValueError(f'Params.{name}: {error}') from error
        lines.append(f'        {field_type} {name}{{}};')
        checks.extend([
            f"    static_assert(offsetof(Params, {name}) == {binding['offset']});",
            f"    static_assert(sizeof(Params::{name}) == {binding['size']});",
        ])
    lines.extend(['    };', '    static_assert(std::is_standard_layout_v<Params> && std::is_trivially_copyable_v<Params>);'])
    lines.extend(checks)
    # Slang reports the last byte used, while C++ includes tail padding. All
    # field offsets and widths must match, and only tail padding is permitted.
    lines.extend([
        f'    inline constexpr std::uint32_t reflected_size = {size};',
        '    static_assert(sizeof(Params) == (reflected_size + alignof(Params) - 1) / alignof(Params) * alignof(Params));',
        '    inline constexpr std::uint32_t push_data_size = sizeof(Params);',
        '    static_assert(push_data_size <= ::hatsune::MAX_PUSH_DATA_SIZE);',
    ])
    return '\n'.join(lines)


def layout_header(name, entry, reflection):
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
    return f'''// Generated from Slang reflection. Do not edit.
#pragma once
#include <hatsune/hatsune.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace hatsune::shaders::{identifier(name)}
{{
    inline constexpr char source_entry[] = "{identifier(entry)}";
    inline constexpr std::array<std::uint32_t, {len(slots)}> heap_bindings{{{bindings}}};
{groups}{push_layout(reflection.get('parameters', []))}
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
    parser.add_argument('entry')
    args = parser.parse_args()
    base = args.base
    try:
        reflection = json.loads(base.with_suffix('.json').read_text(encoding='utf-8'))
        layout = layout_header(base.name, args.entry, reflection)
        spirv = spirv_header(base.name, base.with_suffix('.spv').read_bytes())
        base.with_suffix('.hpp').write_text(layout, encoding='utf-8')
        base.with_suffix('.spv.hpp').write_text(spirv, encoding='utf-8')
    except (OSError, ValueError, TypeError, KeyError) as error:
        parser.error(f'{base.name} ({args.entry}): {error}')


if __name__ == '__main__':
    main()

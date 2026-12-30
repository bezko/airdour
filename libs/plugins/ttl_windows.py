import re

def strip_inline_display_ttl(text):
    out = []
    for line in text.splitlines(True):
        stripped = line.strip()
        if stripped.startswith('@prefix idpy:') or stripped.startswith('idpy:'):
            continue
        if 'lv2:extensionData idpy:interface' in stripped:
            continue
        if 'idpy:' in line:
            line = re.sub(r',\s*idpy:[A-Za-z0-9_]+', '', line)
            line = re.sub(r'idpy:[A-Za-z0-9_]+\s*,\s*', '', line)
        out.append(line)
    return ''.join(out)

def ttl_source(bld, filename):
    if not bld.is_defined('AIRDOUR_WINDOWS_ONLY'):
        return filename
    src = bld.path.find_resource(filename)
    text = src.read(encoding='latin-1')
    if 'idpy:' not in text:
        return filename
    node = bld.path.get_bld().make_node(filename)
    node.parent.mkdir()
    node.write(strip_inline_display_ttl(text), encoding='latin-1')
    return node

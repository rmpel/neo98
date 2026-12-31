#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The DDE commands that fill Program Manager, from NT's own PARTIAL.INF.

nt_groups.py PARTIAL.INF SYSTEM_ROOT OUT
"""
import re
import sys
from pathlib import Path

ORDER = [('Accessories', 'AccessoriesItemsENG', None), ('AdminTools', 'AdminToolsItemsENG', 'AdminToolsItemsWinnt'),
         ('Games', 'GamesItemsENG', None), ('Startup', None, None), ('Main', 'MainItemsENG', 'MainItemsWinntI386')]


def sections(text):
    found, name = {}, None
    for line in text.splitlines():
        line = line.strip()
        if line.startswith('['):
            name = line[1:line.index(']')]
            found[name] = []
        elif name and line and not line.startswith(';'):
            found[name].append(line)
    return found


def commands(inf, root):
    data = sections(inf)
    titles = dict((k.strip(), v.strip().strip('"')) for k, v in (l.split('=', 1) for l in data['ProgmanGroupsDescriptionENG']))
    files = {p.name.lower() for d in (root, root / 'system32') for p in d.iterdir()}
    folder = 'C:\\' + root.name.upper()
    for group, items, wanted in ORDER:
        yield f'[CreateGroup("{titles[group]}")]'
        yield f'[ShowGroup("{titles[group]}",1)]'
        for line in data[items] if items else []:
            key, value = line.split('=', 1)
            title, file, command, icon, number = [f.strip().strip('"') for f in re.findall(r'"[^"]*"|[^,"]+(?=,|$)', value) if f.strip()]
            if (wanted and key.strip() not in data[wanted]) or file.lower() not in files:
                continue
            command = command.replace('%windir%', folder)
            yield f'[AddItem("{command}","{title}"{f",{icon},{number}" if icon else ""})]'
        yield f'[ShowGroup("{titles[group]}",{1 if group == "Main" else 6})]'


if __name__ == '__main__':
    Path(sys.argv[3]).write_text('\r\n'.join(commands(Path(sys.argv[1]).read_text('latin-1'), Path(sys.argv[2]))) + '\r\n')

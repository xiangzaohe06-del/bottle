"""Rebuild complete ER diagrams/data dictionaries and optional server SQL from source."""
import argparse
import re
import sqlite3
import sys
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))


def er_svg(connection, title):
    """Offline, zoomable vector diagram; includes every column and real FK edge."""
    tables = [row[0] for row in connection.execute(
        "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name")]
    columns = {table: connection.execute(f'PRAGMA table_info("{table}")').fetchall() for table in tables}
    foreign = {table: connection.execute(f'PRAGMA foreign_key_list("{table}")').fetchall() for table in tables}
    # Collapse cycles before ranking tables, including the job/model relationship.
    reach = {table: {row[2] for row in foreign[table]} for table in tables}
    for _ in tables:
        reach = {table: parents | set().union(*(reach[p] for p in parents)) for table, parents in reach.items()}
    groups = []
    remaining = set(tables)
    while remaining:
        table = min(remaining)
        group = {table} | {other for other in remaining if other in reach[table] and table in reach[other]}
        groups.append(group)
        remaining -= group
    group_of = {table: index for index, group in enumerate(groups) for table in group}
    ranks = [0] * len(groups)
    for _ in groups:
        ranks = [max([0] + [ranks[group_of[parent]] + 1 for table in group for parent in reach[table]
                            if group_of[parent] != index]) for index, group in enumerate(groups)]
    boxes = {}
    for rank in sorted(set(ranks)):
        y = 110
        for table in tables:
            if ranks[group_of[table]] != rank:
                continue
            height = 45 + len(columns[table]) * 23
            boxes[table] = (40 + rank * 410, y, 330, height)
            y += height + 40
    width = max(box[0] + box[2] for box in boxes.values()) + 40
    height = max(box[1] + box[3] for box in boxes.values()) + 45
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
           f'<title>{escape(title)}</title>',
           '<style>text{font-family:Consolas,"Microsoft YaHei",monospace;fill:#283b36}.edge{fill:none;stroke:#65877f;stroke-width:1.4;opacity:.48}.node:hover rect{stroke:#c16c45;stroke-width:3}</style>',
           '<defs><marker id="fk" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M 0 0 L 10 5 L 0 10 z" fill="#65877f"/></marker></defs>',
           f'<rect width="{width}" height="{height}" fill="#fafaf6"/>',
           f'<text x="40" y="40" font-size="25" font-weight="bold">{escape(title)}</text>',
           '<text x="40" y="72" font-size="14">FK arrows point to referenced keys. PK = primary key; FK = foreign key. Cardinality and unique constraints: companion ER.md.</text>']
    for child in tables:
        for row in foreign[child]:
            parent, field, referenced = row[2:5]
            cx, cy, cw, _ = boxes[child]
            px, py, pw, _ = boxes[parent]
            child_index = next(i for i, col in enumerate(columns[child]) if col[1] == field)
            parent_index = next(i for i, col in enumerate(columns[parent]) if col[1] == referenced)
            sy, ey = cy + 57 + child_index * 23, py + 57 + parent_index * 23
            sx, ex = cx, px + pw
            if cx == px:
                sx, ex = cx + cw, px + pw
                control1, control2 = sx + 45, ex + 45
            else:
                control1, control2 = sx - 55, ex + 55
            svg.append(f'<path class="edge" d="M {sx} {sy} C {control1} {sy}, {control2} {ey}, {ex} {ey}" marker-end="url(#fk)"><title>{child}.{field} → {parent}.{referenced}</title></path>')
    for table, (x, y, w, h) in boxes.items():
        svg += ['<g class="node">', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="white" stroke="#9daf9d"/>',
                f'<rect x="{x}" y="{y}" width="{w}" height="35" rx="6" fill="#dfeadb" stroke="none"/>',
                f'<text x="{x+12}" y="{y+24}" font-size="17" font-weight="bold">{table}</text>']
        fk_names = {row[3] for row in foreign[table]}
        for index, (_, name, dtype, required, default, pk) in enumerate(columns[table]):
            key = ('PK ' if pk else '') + ('FK ' if name in fk_names else '')
            text = f'{key}{name} : {dtype}'
            svg.append(f'<text x="{x+12}" y="{y+61+index*23}" font-size="12">{escape(text)}</text>')
        svg.append('</g>')
    svg.append('</svg>')
    return '\n'.join(svg) + '\n'


def er_document(connection, title, schema):
    tables = [row[0] for row in connection.execute(
        "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name")]
    diagram = ['erDiagram']
    relationships = []
    dictionary = []
    for table in tables:
        columns = connection.execute(f'PRAGMA table_info("{table}")').fetchall()
        foreign = connection.execute(f'PRAGMA foreign_key_list("{table}")').fetchall()
        fk = {row[3]: row for row in foreign}
        unique = []
        for index in connection.execute(f'PRAGMA index_list("{table}")').fetchall():
            if index[2]:
                unique.append([row[2] for row in connection.execute(f'PRAGMA index_info("{index[1]}")')])
        diagram.append(f'    {table} {{')
        dictionary += [f'### `{table}`', '', '| 字段 | 类型 | 键 | 可空 | 默认值 |',
                       '|---|---|---|---|---|']
        for _, name, dtype, required, default, primary in columns:
            keys = []
            if primary:
                keys.append('PK')
            if name in fk:
                keys.append('FK')
            if [name] in unique:
                keys.append('UK')
            key = ','.join(keys)
            mtype = re.sub(r'[^A-Za-z0-9_]', '_', dtype or 'TEXT')
            diagram.append(f'        {mtype} {name}' + (f' {key}' if key else ''))
            dictionary.append(f'| `{name}` | {dtype} | {key or "—"} | {"否" if required or primary else "是"} | {default if default is not None else "—"} |')
        diagram.append('    }')
        for row in foreign:
            parent, child_column, parent_column = row[2:5]
            column = next(c for c in columns if c[1] == child_column)
            left = '||' if column[3] or column[5] else '|o'
            right = 'o|' if [child_column] in unique else 'o{'
            identifying = bool(column[5])
            connector = '--' if identifying else '..'
            relationships.append(f'    {parent} {left}{connector}{right} {table} : "{child_column}"')
        dictionary.append('')
        for constraint in unique:
            dictionary += ['唯一约束：`' + ', '.join(constraint) + '`。', '']
        for row in foreign:
            dictionary += [f'外键：`{row[3]}` → `{row[2]}.{row[4]}`，删除策略 `{row[6]}`。', '']
    diagram += relationships
    mmd = '\n'.join(diagram) + '\n'
    doc = f'# {title}\n\n由 `scripts/export_database_docs.py` 根据实际结构生成，共 {len(tables)} 张表、{len(relationships)} 条外键关系。\n\n'
    doc += f'建表来源：`{schema}`。PK 为主键，FK 为外键，UK 为单列唯一键；复合唯一约束在数据字典中列出。关系表示数据库约束，业务上传来源等非外键引用不会伪画成外键。\n\n'
    doc += '```mermaid\n' + mmd + '```\n\n## 完整字段与约束\n\n' + '\n'.join(dictionary)
    return mmd, doc


def export_local():
    with sqlite3.connect(':memory:') as connection:
        connection.executescript((ROOT / 'database/sqlite/schema.sql').read_text(encoding='utf-8'))
        mmd, doc = er_document(connection, '单机 SQLite 完整 ER 图与数据字典', 'database/sqlite/schema.sql')
        (ROOT / 'database/LOCAL_ER.mmd').write_text(mmd, encoding='utf-8')
        (ROOT / 'database/LOCAL_ER.md').write_text(doc, encoding='utf-8')
        (ROOT / 'database/LOCAL_ER.svg').write_text(er_svg(connection, 'Bottle Lab / Local SQLite ER'), encoding='utf-8')


def export_server():
    from sqlalchemy.dialects import sqlite, postgresql
    from sqlalchemy.schema import CreateTable, CreateIndex, AddConstraint
    from server.db import Base
    for dialect, filename in [(sqlite.dialect(), 'server_sqlite.sql'),
                              (postgresql.dialect(), 'server_postgresql.sql')]:
        statements = []
        if dialect.name == 'sqlite':
            statements.append('PRAGMA foreign_keys=ON')
        statements.append('BEGIN')
        # PostgreSQL circular job/model FKs must be added after all tables exist.
        tables = list(Base.metadata.sorted_tables)
        for table in tables:
            statements.append(str(CreateTable(table).compile(dialect=dialect)).strip())
        for table in tables:
            for index in sorted(table.indexes, key=lambda value: value.name):
                statements.append(str(CreateIndex(index).compile(dialect=dialect)))
        if dialect.name == 'postgresql':
            for table in tables:
                for constraint in sorted(table.foreign_key_constraints, key=lambda value: value.name or ''):
                    if constraint.use_alter:
                        statements.append(str(AddConstraint(constraint).compile(dialect=dialect)))
        statements += ["INSERT INTO schema_version(id) VALUES(1)",
                       "INSERT INTO categories(id,name) VALUES(0,'bottle')", 'COMMIT']
        header = '-- Generated from server/db.py; initialize an EMPTY server database only.\n'
        header += '-- Python ORM defaults are supplied by the service, not SQL DEFAULT clauses.\n'
        header += '-- Create the authenticated administrator with: python -m server.admin --username admin --role admin\n'
        script = header + ';\n\n'.join(statements) + ';\n'
        (ROOT / 'database' / filename).write_text(script, encoding='utf-8')
        if dialect.name == 'sqlite':
            with sqlite3.connect(':memory:') as connection:
                connection.executescript(script)
                mmd, doc = er_document(connection, 'C/S 服务端完整 ER 图与数据字典', 'server/db.py')
                (ROOT / 'database/SERVER_ER.mmd').write_text(mmd, encoding='utf-8')
                (ROOT / 'database/SERVER_ER.md').write_text(doc, encoding='utf-8')
                (ROOT / 'database/SERVER_ER.svg').write_text(er_svg(connection, 'Bottle Lab / Server ER'), encoding='utf-8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--include-server', action='store_true', help='Requires requirements/api.txt')
    args = parser.parse_args()
    export_local()
    if args.include_server:
        export_server()
    print('Database documents regenerated.')


if __name__ == '__main__':
    main()

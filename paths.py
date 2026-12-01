#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Генератор блок-схем C++ проекта на трёх уровнях:

  1. ОБЩИЙ  — один .dot/.png на весь проект (все файлы, все функции верхним уровнем).
  2. ПО ФАЙЛАМ — отдельный .dot/.png на каждый .cpp (только функции этого файла).
  3. ПО ФУНКЦИЯМ — отдельный .dot/.png на каждую функцию (детальный разбор тела).

Раскладка «с воздухом»:
  • rankdir=LR, nodesep/ranksep увеличены,
  • в общем графе — слои от main(),
  • взаимные вызовы и сироты — в отдельных кластерах,
  • обратные рёбра — пунктиром без влияния на слои.

Запускается из IDLE (F5) или из консоли: python chart.py
"""

from __future__ import annotations

import os
import re
import sys
import traceback
from collections import defaultdict, deque
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Set, Tuple

try:
    import graphviz  # type: ignore
    HAS_GRAPHVIZ = True
except ImportError:
    HAS_GRAPHVIZ = False

# ---------- Graphviz в PATH, если он установлен, но не виден ----------
_GRAPHVIZ_DIRS = [
    r"C:\Program Files\Graphviz\bin",
    r"C:\Program Files (x86)\Graphviz\bin",
    os.path.expandvars(r"%LOCALAPPDATA%\Programs\Graphviz\bin"),
    "/usr/local/bin", "/opt/homebrew/bin", "/usr/bin",
]
for _d in _GRAPHVIZ_DIRS:
    if os.path.isdir(_d) and _d not in os.environ.get("PATH", ""):
        os.environ["PATH"] = _d + os.pathsep + os.environ.get("PATH", "")


# ===========================================================================
# 1. Очистка C++ от комментариев/литералов
# ===========================================================================

_RE_RAW_STRING    = re.compile(r'R"([^(]*)\((.*?)\)\1"', re.DOTALL)
_RE_BLOCK_COMMENT = re.compile(r"/\*.*?\*/", re.DOTALL)
_RE_LINE_COMMENT  = re.compile(r"//[^\n]*")
_RE_STRING        = re.compile(r'"(?:\\.|[^"\\])*"')
_RE_CHAR          = re.compile(r"'(?:\\.|[^'\\])*'")


def strip_cpp_noise(src: str) -> str:
    def _nl(m: re.Match) -> str:
        return "\n" * m.group(0).count("\n")
    src = _RE_RAW_STRING.sub(lambda m: '""' + "\n" * m.group(0).count("\n"), src)
    src = _RE_BLOCK_COMMENT.sub(_nl, src)
    src = _RE_LINE_COMMENT.sub("", src)
    src = _RE_STRING.sub('""', src)
    src = _RE_CHAR.sub("''", src)
    return src


# ===========================================================================
# 2. Поиск функций
# ===========================================================================

_RE_FUNC = re.compile(
    r"""
    (?P<ret>(?:[\w:<>,\s\*&]+?))\s+
    (?P<name>[A-Za-z_]\w*(?:::\w+)*)\s*
    \((?P<args>[^;{}]*?)\)\s*
    (?:const\s*)?(?:noexcept\s*)?(?:override\s*)?(?:final\s*)?
    \{
    """,
    re.VERBOSE,
)

_NON_RETURN_KEYWORDS = {
    "if", "for", "while", "switch", "return", "else", "do", "case",
    "catch", "try", "new", "delete", "sizeof", "typedef", "using",
    "struct", "class", "enum", "namespace", "template",
}


def find_matching_brace(src: str, open_pos: int) -> int:
    depth, i, n = 0, open_pos, len(src)
    while i < n:
        c = src[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


@dataclass
class Function:
    file_rel: str
    name: str
    ret: str
    args: str
    body: str
    start_line: int

    @property
    def uid(self) -> str:
        return f"{self.file_rel}::{self.name}@{self.start_line}"


def extract_functions(src: str, file_rel: str) -> List[Function]:
    src = strip_cpp_noise(src)
    out: List[Function] = []
    for m in _RE_FUNC.finditer(src):
        ret  = (m.group("ret")  or "").strip()
        name = (m.group("name") or "").strip()
        if not ret or not name:
            continue
        parts = ret.split()
        if not parts or parts[-1] in _NON_RETURN_KEYWORDS:
            continue
        if name in _NON_RETURN_KEYWORDS or ret in ("return", "else"):
            continue
        ob = m.end() - 1
        cb = find_matching_brace(src, ob)
        if cb == -1:
            continue
        out.append(Function(
            file_rel=file_rel, name=name, ret=ret,
            args=m.group("args").strip(),
            body=src[ob + 1:cb],
            start_line=src.count("\n", 0, m.start()) + 1,
        ))
    return out


# ===========================================================================
# 3. Вспомогательное: статистика тела, поиск вызовов
# ===========================================================================

_RE_STMT = {
    "if":     re.compile(r"\bif\s*\("),
    "for":    re.compile(r"\bfor\s*\("),
    "while":  re.compile(r"\bwhile\s*\("),
    "switch": re.compile(r"\bswitch\s*\("),
}


def body_stats(body: str) -> Dict[str, int]:
    clean = strip_cpp_noise(body)
    return {k: len(rx.findall(clean)) for k, rx in _RE_STMT.items()}


_RE_CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")


def find_calls(body: str, known: Set[str]) -> Set[str]:
    clean = strip_cpp_noise(body)
    return {m.group(1) for m in _RE_CALL.finditer(clean) if m.group(1) in known}


# ===========================================================================
# 4. Модель проекта
# ===========================================================================

@dataclass
class FuncNode:
    uid: str
    file_rel: str
    name: str
    ret: str
    args: str
    stats: Dict[str, int]
    is_main: bool = False


@dataclass
class ProjectGraph:
    title: str
    nodes: Dict[str, FuncNode] = field(default_factory=dict)
    edges: List[Tuple[str, str, str]] = field(default_factory=list)  # (from, to, kind)
    main_id: Optional[str] = None


def _safe_id(s: str) -> str:
    return re.sub(r"[^\w]", "_", s)


def _short_ident(p: str) -> str:
    p = p.split("=")[0].strip()
    w = re.findall(r"[A-Za-z_]\w*", p)
    return w[-1] if w else p


def _short_args(args: str) -> str:
    parts = [p.strip() for p in args.split(",") if p.strip()]
    if len(parts) <= 3:
        return ", ".join(_short_ident(p) for p in parts)
    return ", ".join(_short_ident(p) for p in parts[:2]) + ", …"


def build_project(root: Path, files: List[Path]) -> ProjectGraph:
    pg = ProjectGraph(title=f"Проект: {root.name}")
    name_to_nodes: Dict[str, List[str]] = defaultdict(list)

    # проходим по файлам один раз — сохраняем исходники и функции
    sources: Dict[str, str] = {}
    all_funcs: List[Function] = []
    for cpp in files:
        try:
            src = cpp.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            print(f"[!] Не удалось прочитать {cpp}: {e}")
            continue
        rel = str(cpp.relative_to(root)).replace("\\", "/")
        sources[rel] = src
        fns = extract_functions(src, rel)
        all_funcs.extend(fns)
        for fn in fns:
            nid = fn.uid
            pg.nodes[nid] = FuncNode(
                uid=nid, file_rel=rel, name=fn.name, ret=fn.ret,
                args=fn.args, stats=body_stats(fn.body),
                is_main=(fn.name == "main"),
            )
            name_to_nodes[fn.name].append(nid)
            if fn.name == "main":
                pg.main_id = nid

    known = set(name_to_nodes.keys())
    for fn in all_funcs:
        caller = fn.uid
        if caller not in pg.nodes:
            continue
        for callee in find_calls(fn.body, known):
            if callee == fn.name:
                continue
            for target in name_to_nodes[callee]:
                if target != caller:
                    pg.edges.append((caller, target, "call"))

    pg.edges = _classify_edges(pg)
    return pg


def _classify_edges(pg: ProjectGraph) -> List[Tuple[str, str, str]]:
    adj: Dict[str, List[str]] = defaultdict(list)
    for a, b, _ in pg.edges:
        adj[a].append(b)
    indeg = {nid: 0 for nid in pg.nodes}
    for _, b, _ in pg.edges:
        indeg[b] = indeg.get(b, 0) + 1
    roots = [pg.main_id] if pg.main_id else [n for n, d in indeg.items() if d == 0]
    if not roots:
        roots = list(pg.nodes.keys())

    level: Dict[str, int] = {}
    q = deque((r, 0) for r in roots)
    while q:
        nid, d = q.popleft()
        if nid in level and level[nid] <= d:
            continue
        level[nid] = d
        for nxt in adj[nid]:
            q.append((nxt, d + 1))
    for nid in pg.nodes:
        level.setdefault(nid, 0)

    edge_set = {(a, b) for a, b, _ in pg.edges}
    mutual = set()
    for a, b, _ in pg.edges:
        if (b, a) in edge_set:
            mutual.add((a, b)); mutual.add((b, a))

    result: List[Tuple[str, str, str]] = []
    for a, b, _ in pg.edges:
        if (a, b) in mutual:
            result.append((a, b, "cycle"))
        elif level[b] > level[a]:
            result.append((a, b, "call"))
        else:
            result.append((a, b, "back"))
    return result


def _compute_levels(pg: ProjectGraph) -> Dict[str, int]:
    adj: Dict[str, List[str]] = defaultdict(list)
    for a, b, _ in pg.edges:
        adj[a].append(b)
    indeg = {nid: 0 for nid in pg.nodes}
    for _, b, _ in pg.edges:
        indeg[b] = indeg.get(b, 0) + 1
    roots = [pg.main_id] if pg.main_id else [n for n, d in indeg.items() if d == 0]
    if not roots:
        roots = list(pg.nodes.keys())
    level: Dict[str, int] = {}
    q = deque((r, 0) for r in roots)
    while q:
        nid, d = q.popleft()
        if nid in level and level[nid] <= d:
            continue
        level[nid] = d
        for nxt in adj[nid]:
            q.append((nxt, d + 1))
    for nid in pg.nodes:
        level.setdefault(nid, 0)
    return level


# ===========================================================================
# 5. DOT-рендер для функций верхнего уровня (общий граф и граф на файл)
# ===========================================================================

_FILE_COLORS = [
    "#e3f2fd", "#f3e5f5", "#e8f5e9", "#fff3e0", "#fce4ec",
    "#e0f7fa", "#f9fbe7", "#ede7f6", "#fffde7", "#efebe9",
]


def _esc(t: str) -> str:
    return t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def _badge(stats: Dict[str, int]) -> str:
    return " ".join(f"{k}×{v}" for k, v in stats.items() if v)


def _node_line(fn: FuncNode, indent: str = "      ") -> str:
    if fn.is_main:
        shape, fill = "oval", "#a5d6a7"
    elif fn.ret.strip() in ("void", ""):
        shape, fill = "box", "#f5f5f5"
    else:
        shape, fill = "box", "#e0f7fa"
    sig = f"{fn.name}({_short_args(fn.args)})"
    ret = fn.ret.strip() or "void"
    badge = _badge(fn.stats)
    label = f"{sig}\\n→ {ret}" + (f"\\n{badge}" if badge else "")
    return (f'{indent}{_safe_id(fn.uid)} '
            f'[shape={shape}, style="filled,rounded", fillcolor="{fill}", '
            f'label="{label}", tooltip="{_esc(fn.uid)}"];')


def _graph_attrs(rankdir: str = "LR") -> List[str]:
    return [
        '  graph [',
        f'    rankdir={rankdir},',
        '    fontname="Helvetica",',
        '    bgcolor="white",',
        '    compound=true,',
        '    newrank=true,',
        '    nodesep=0.55,',   # больше воздуха по вертикали
        '    ranksep=1.10,',   # больше воздуха между слоями
        '    splines=spline,',
        '    pad=0.4',
        '  ];',
        '  node [fontname="Helvetica", fontsize=11, '
        'shape=box, style="filled,rounded", fillcolor="#f5f5f5", '
        'margin="0.18,0.10"];',
        '  edge [fontname="Helvetica", fontsize=9, color="#546e7a", '
        'arrowsize=0.8];',
    ]


def _render_edges(L: List[str], edges: List[Tuple[str, str, str]],
                  id_map) -> None:
    seen = set()
    for a, b, kind in edges:
        if a not in id_map or b not in id_map:
            continue
        key = (a, b)
        if key in seen:
            continue
        seen.add(key)
        A, B = id_map[a], id_map[b]
        if kind == "call":
            L.append(f'  {A} -> {B} [color="#37474f"];')
        elif kind == "cycle":
            L.append(f'  {A} -> {B} [color="#ef6c00", style="dashed", '
                     f'constraint=false];')
        else:
            L.append(f'  {A} -> {B} [color="#b0bec5", style="dotted", '
                     f'constraint=false];')


def project_to_dot(pg: ProjectGraph) -> str:
    """Общий граф по проекту: каждый файл — кластер, функции — узлы."""
    L = ["digraph project {"]
    L.extend(_graph_attrs("LR"))
    L.append(f'  label="{_esc(pg.title)}";')
    L.append('  labelloc="t"; fontsize=18;')
    L.append("")

    levels = _compute_levels(pg)
    indeg = {nid: 0 for nid in pg.nodes}
    outdeg = {nid: 0 for nid in pg.nodes}
    for a, b, _ in pg.edges:
        outdeg[a] = outdeg.get(a, 0) + 1
        indeg[b]  = indeg.get(b, 0) + 1

    cycle_nodes = {x for a, b, k in pg.edges if k == "cycle" for x in (a, b)}
    orphans = {nid for nid in pg.nodes
               if indeg[nid] == 0 and outdeg[nid] == 0 and nid != pg.main_id}

    by_file: Dict[str, List[FuncNode]] = defaultdict(list)
    for n in sorted(pg.nodes.values(), key=lambda v: (v.file_rel, levels.get(v.uid, 99))):
        by_file[n.file_rel].append(n)

    # основной поток
    L.append('  subgraph cluster_flow {')
    L.append('    label="Основной поток";')
    L.append('    style="rounded,filled"; fillcolor="#fafafa"; color="#90a4ae"; fontsize=14;')
    for i, (rel, funcs) in enumerate(sorted(by_file.items())):
        color = _FILE_COLORS[i % len(_FILE_COLORS)]
        L.append(f'    subgraph cluster_file_{_safe_id(rel)} {{')
        L.append(f'      label="{_esc(rel)}"; style="filled"; '
                 f'fillcolor="{color}"; color="#b0bec5"; fontsize=12;')
        for fn in funcs:
            if fn.uid in cycle_nodes or fn.uid in orphans:
                continue
            L.append(_node_line(fn))
        L.append("    }")
    L.append("  }")
    L.append("")

    if cycle_nodes:
        L.append('  subgraph cluster_cycles {')
        L.append('    label="Взаимные / рекурсивные вызовы";')
        L.append('    style="rounded,filled"; fillcolor="#fff8e1"; color="#ffb300"; fontsize=13;')
        for nid in sorted(cycle_nodes):
            L.append(_node_line(pg.nodes[nid], indent="    "))
        L.append("  }")
        L.append("")

    if orphans:
        L.append('  subgraph cluster_orphans {')
        L.append('    label="Утилиты / не вызываются";')
        L.append('    style="rounded,filled"; fillcolor="#eceff1"; color="#78909c"; fontsize=13;')
        for nid in sorted(orphans):
            L.append(_node_line(pg.nodes[nid], indent="    "))
        L.append("  }")
        L.append("")

    # выравнивание
    if pg.main_id:
        L.append(f'  {{ rank=same; {_safe_id(pg.main_id)}; }}')
    for lv in (1, 2):
        ids = [nid for nid, l in levels.items() if l == lv]
        if ids:
            L.append("  { rank=same; " +
                     "; ".join(_safe_id(i) for i in sorted(ids)) + "; }")
    L.append("")

    id_map = {uid: _safe_id(uid) for uid in pg.nodes}
    _render_edges(L, pg.edges, id_map)
    L.append("}")
    return "\n".join(L)


def file_to_dot(pg: ProjectGraph, rel: str) -> str:
    """Схема только по одному файлу: узлы этого файла + вызовы внутри и наружу."""
    L = ["digraph file {"]
    L.extend(_graph_attrs("LR"))
    L.append(f'  label="{_esc(rel)}";')
    L.append('  labelloc="t"; fontsize=16;')
    L.append("")

    own_ids = {uid for uid, n in pg.nodes.items() if n.file_rel == rel}
    own = [pg.nodes[uid] for uid in own_ids]

    # внутренние вызовы
    inside  = [(a, b, k) for (a, b, k) in pg.edges if a in own_ids and b in own_ids]
    # вызовы наружу (только исходящие, чтобы не разрастаться)
    outside = [(a, b, k) for (a, b, k) in pg.edges if a in own_ids and b not in own_ids]

    # узлы
    L.append('  subgraph cluster_own {')
    L.append('    label="Функции файла"; style="filled"; '
             'fillcolor="#e3f2fd"; color="#90a4ae"; fontsize=12;')
    for fn in sorted(own, key=lambda n: n.start_line if hasattr(n, "start_line") else 0):
        L.append(_node_line(fn))
    L.append("  }")
    L.append("")

    # внешние узлы-заглушки
    ext_files = sorted({pg.nodes[b].file_rel for _, b, _ in outside})
    if ext_files:
        L.append('  subgraph cluster_ext {')
        L.append('    label="Внешние (из других файлов)"; style="filled"; '
                 'fillcolor="#fff3e0"; color="#ffb74d"; fontsize=12;')
        for b in sorted({b for _, b, _ in outside}):
            n = pg.nodes[b]
            fake = FuncNode(
                uid=n.uid, file_rel=n.file_rel, name=n.name,
                ret=n.ret, args=n.args, stats={}, is_main=False,
            )
            L.append(_node_line(fake))
        L.append("  }")
        L.append("")

    id_map = {uid: _safe_id(uid) for uid in set(list(own_ids) + [b for _, b, _ in outside])}
    _render_edges(L, inside, id_map)
    _render_edges(L, outside, id_map)
    L.append("}")
    return "\n".join(L)


# ===========================================================================
# 6. Детальная блок-схема одной функции (внутренний алгоритм)
# ===========================================================================

_RE_IO = re.compile(r"\b(cout|cin|cerr|clog|printf|scanf|puts|fprintf|fscanf|"
                    r"std::cout|std::cin|std::cerr|std::endl)\b")


class FunctionParser:
    """Превращает тело функции в блок-схему (алгоритм внутри)."""

    def __init__(self, body: str, title: str):
        self.body = body
        self.fc = Flowchart(title=title)
        self.pos = 0
        self.n = len(body)

    def skip_ws(self) -> None:
        while self.pos < self.n and self.body[self.pos].isspace():
            self.pos += 1

    def read_until(self, stops: str) -> str:
        start, depth = self.pos, 0
        while self.pos < self.n:
            c = self.body[self.pos]
            if c in "([":
                depth += 1
            elif c in ")]":
                depth -= 1
            elif c == "{" and depth == 0:
                break
            elif c in stops and depth == 0:
                break
            self.pos += 1
        return self.body[start:self.pos]

    def match_kw(self, kw: str) -> bool:
        if not self.body.startswith(kw, self.pos):
            return False
        end = self.pos + len(kw)
        if end < self.n and (self.body[end].isalnum() or self.body[end] == "_"):
            return False
        self.pos = end
        return True

    def read_parens(self) -> str:
        self.skip_ws()
        if self.pos >= self.n or self.body[self.pos] != "(":
            return ""
        depth, start = 0, self.pos + 1
        while self.pos < self.n:
            c = self.body[self.pos]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    self.pos += 1
                    return self.body[start:self.pos - 1]
            self.pos += 1
        return ""

    def parse_block(self, entry: int) -> Optional[int]:
        cur = entry
        while True:
            self.skip_ws()
            if self.pos >= self.n or self.body[self.pos] == "}":
                return cur
            _, nxt = self.parse_statement(cur)
            if nxt is None:
                return None
            cur = nxt

    def parse_statement(self, cur: int):
        self.skip_ws()
        if self.pos >= self.n:
            return None, None
        if self.body[self.pos] == ";":
            self.pos += 1
            return None, cur
        if self.body[self.pos] == "{":
            self.pos += 1
            nxt = self.parse_block(cur)
            self.skip_ws()
            if self.pos < self.n and self.body[self.pos] == "}":
                self.pos += 1
            return None, nxt

        if self.match_kw("if"):     return self.parse_if(cur)
        if self.match_kw("while"):  return self.parse_while(cur)
        if self.match_kw("do"):     return self.parse_do(cur)
        if self.match_kw("for"):    return self.parse_for(cur)
        if self.match_kw("switch"): return self.parse_switch(cur)

        if self.match_kw("return"):
            expr = self.read_until(";").strip()
            if self.pos < self.n and self.body[self.pos] == ";":
                self.pos += 1
            nid = self.fc.new_node("end", "return" + (f" {expr}" if expr else ""))
            self.fc.link(cur, nid)
            return nid, None
        if self.match_kw("break"):
            if self.pos < self.n and self.body[self.pos] == ";":
                self.pos += 1
            nid = self.fc.new_node("process", "break")
            self.fc.link(cur, nid)
            return nid, None
        if self.match_kw("continue"):
            if self.pos < self.n and self.body[self.pos] == ";":
                self.pos += 1
            nid = self.fc.new_node("process", "continue")
            self.fc.link(cur, nid)
            return nid, None

        text = self.read_until(";").strip()
        if self.pos < self.n and self.body[self.pos] == ";":
            self.pos += 1
        if not text:
            return None, cur
        kind = "io" if _RE_IO.search(text) else "process"
        nid = self.fc.new_node(kind, text)
        self.fc.link(cur, nid)
        return nid, nid

    def parse_if(self, cur: int):
        cond = self.read_parens().strip() or "?"
        cid = self.fc.new_node("cond", cond)
        self.fc.link(cur, cid)
        self.skip_ws()
        then_first = self.fc._counter + 1
        then_next = self.parse_statement(cid)[1]
        self.fc.edges = [(a, b, ("Да" if (a == cid and b == then_first) else l))
                         for (a, b, l) in self.fc.edges]
        else_next = None
        has_else = False
        self.skip_ws()
        if self.match_kw("else"):
            has_else = True
            else_first = self.fc._counter + 1
            else_next = self.parse_statement(cid)[1]
            self.fc.edges = [(a, b, ("Нет" if (a == cid and b == else_first) else l))
                             for (a, b, l) in self.fc.edges]
        merge = self.fc.ghost_node()
        if has_else:
            if then_next is not None: self.fc.link(then_next, merge)
            if else_next is not None: self.fc.link(else_next, merge)
        else:
            if then_next is not None: self.fc.link(then_next, merge)
            self.fc.link(cid, merge, "Нет")
        return None, merge

    def parse_while(self, cur: int):
        cond = self.read_parens().strip() or "?"
        cid = self.fc.new_node("cond", cond)
        self.fc.link(cur, cid)
        body_first = self.fc._counter + 1
        body_next = self.parse_statement(cid)[1]
        if body_next is not None:
            self.fc.link(body_next, cid)
        self.fc.edges = [(a, b, ("Да" if (a == cid and b == body_first) else l))
                         for (a, b, l) in self.fc.edges]
        exit_id = self.fc.ghost_node()
        self.fc.link(cid, exit_id, "Нет")
        return None, exit_id

    def parse_do(self, cur: int):
        body_first = self.fc._counter + 1
        body_next = self.parse_statement(cur)[1]
        self.skip_ws()
        cond = "?"
        if self.match_kw("while"):
            cond = self.read_parens().strip() or "?"
            if self.pos < self.n and self.body[self.pos] == ";":
                self.pos += 1
        cid = self.fc.new_node("cond", cond)
        if body_next is not None:
            self.fc.link(body_next, cid)
        self.fc.link(cid, body_first, "Да")
        exit_id = self.fc.ghost_node()
        self.fc.link(cid, exit_id, "Нет")
        return None, exit_id

    def parse_for(self, cur: int):
        header = self.read_parens()
        parts = _split_top_level(header, ";")
        init = parts[0].strip() if len(parts) > 0 else ""
        cond = parts[1].strip() if len(parts) > 1 else ""
        step = parts[2].strip() if len(parts) > 2 else ""
        entry = cur
        if init:
            init_id = self.fc.new_node("prep", init)
            self.fc.link(cur, init_id)
            entry = init_id
        cid = self.fc.new_node("cond", cond or "истина")
        self.fc.link(entry, cid)
        body_first = self.fc._counter + 1
        body_next = self.parse_statement(cid)[1]
        self.fc.edges = [(a, b, ("Да" if (a == cid and b == body_first) else l))
                         for (a, b, l) in self.fc.edges]
        if step:
            sid = self.fc.new_node("process", step)
            if body_next is not None:
                self.fc.link(body_next, sid)
            self.fc.link(sid, cid)
        elif body_next is not None:
            self.fc.link(body_next, cid)
        exit_id = self.fc.ghost_node()
        self.fc.link(cid, exit_id, "Нет")
        return None, exit_id

    def parse_switch(self, cur: int):
        header = self.read_parens().strip() or "?"
        sid = self.fc.new_node("cond", f"switch ({header})")
        self.fc.link(cur, sid)
        self.skip_ws()
        if self.pos >= self.n or self.body[self.pos] != "{":
            return None, sid
        close = find_matching_brace(self.body, self.pos)
        if close == -1:
            return None, sid
        body = self.body[self.pos + 1:close]
        self.pos = close + 1
        cases = _split_cases(body)
        exit_id = self.fc.ghost_node()
        for label, code in cases:
            case_id = self.fc.new_node("process", label)
            self.fc.link(sid, case_id)
            sub = FunctionParser(code, "")
            sub.fc._counter = self.fc._counter
            sub_next = sub.parse_block(case_id)
            self.fc.nodes.extend(sub.fc.nodes)
            self.fc.edges.extend(sub.fc.edges)
            self.fc._counter = sub.fc._counter
            if sub_next is not None:
                self.fc.link(sub_next, exit_id)
        return None, exit_id

    def build(self) -> "Flowchart":
        start_id = self.fc.new_node("start", "Начало")
        end_id = self.parse_block(start_id)
        stop = self.fc.new_node("end", "Конец")
        if end_id is not None:
            self.fc.link(end_id, stop)
        else:
            for n in self.fc.nodes:
                if n.kind == "end" and n.id != stop:
                    self.fc.link(n.id, stop)
        return self.fc


@dataclass
class Node:
    id: int
    kind: str
    text: str


@dataclass
class Flowchart:
    title: str
    nodes: List[Node] = field(default_factory=list)
    edges: List[Tuple[int, int, str]] = field(default_factory=list)
    _counter: int = 0

    def new_node(self, kind: str, text: str) -> int:
        self._counter += 1
        self.nodes.append(Node(self._counter, kind, text))
        return self._counter

    def ghost_node(self) -> int:
        self._counter += 1
        return self._counter

    def link(self, a: int, b: int, label: str = "") -> None:
        self.edges.append((a, b, label))


def _split_top_level(s: str, sep: str) -> List[str]:
    out, depth, buf = [], 0, []
    for c in s:
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        if c == sep and depth == 0:
            out.append("".join(buf)); buf = []
        else:
            buf.append(c)
    out.append("".join(buf))
    return out


def _split_cases(body: str) -> List[Tuple[str, str]]:
    pattern = re.compile(r"\b(case\s+[^:]+|default)\s*:")
    result: List[Tuple[str, str]] = []
    ms = list(pattern.finditer(body))
    for i, m in enumerate(ms):
        start = m.end()
        end = ms[i + 1].start() if i + 1 < len(ms) else len(body)
        result.append((m.group(1).strip(), body[start:end]))
    return result


_SHAPES = {
    "start":   ("oval",          "filled", "#c8e6c9"),
    "end":     ("oval",          "filled", "#ffcdd2"),
    "io":      ("parallelogram", "filled", "#bbdefb"),
    "cond":    ("diamond",       "filled", "#fff9c4"),
    "prep":    ("hexagon",       "filled", "#d1c4e9"),
    "process": ("box",           "filled", "#f5f5f5"),
}


def flowchart_to_dot(fc: Flowchart) -> str:
    L = ["digraph flowchart {"]
    L.extend(_graph_attrs("TB"))
    L.append(f'  label="{_esc(fc.title)}";')
    L.append('  labelloc="t"; fontsize=14;')
    L.append("")
    real_ids = {n.id for n in fc.nodes}
    all_ids = set(real_ids)
    for a, b, _ in fc.edges:
        all_ids.add(a); all_ids.add(b)
    for n in fc.nodes:
        shape, style, fill = _SHAPES.get(n.kind, _SHAPES["process"])
        label = _esc(n.text) if n.text else " "
        L.append(f'  n{n.id} [shape={shape}, style="{style}", '
                 f'fillcolor="{fill}", label="{label}"];')
    for gid in sorted(all_ids - real_ids):
        L.append(f'  n{gid} [shape=point, width=0.06, style="filled", '
                 f'fillcolor="#455a64", label=""];')
    L.append("")
    for a, b, lbl in fc.edges:
        if lbl:
            L.append(f'  n{a} -> n{b} [label="{_esc(lbl)}"];')
        else:
            L.append(f"  n{a} -> n{b};")
    L.append("}")
    return "\n".join(L)


# ===========================================================================
# 7. Оркестрация: генерируем все три уровня
# ===========================================================================

def _render_dot(dot_src: str, out_path: Path, render: bool) -> None:
    out_path.write_text(dot_src, encoding="utf-8")
    if not render:
        return
    try:
        graphviz.Source(dot_src).render(
            filename=out_path.stem,
            directory=str(out_path.parent),
            format="png", cleanup=True,
        )
    except Exception as e:  # noqa: BLE001
        print(f"  [!] PNG для {out_path.name}: {e}")


def generate_all(root: Path, files: List[Path], render: bool) -> int:
    pg = build_project(root, files)
    if not pg.nodes:
        print("[i] Функции не найдены.")
        return 0

    out_root = root / "flowcharts"
    out_root.mkdir(exist_ok=True)

    # --- 1. Общий граф проекта ---
    print("\n[1/3] Общий граф проекта...")
    _render_dot(project_to_dot(pg), out_root / "project.dot", render)

    # --- 2. Граф на каждый файл ---
    print("[2/3] Схемы по файлам...")
    by_file_dir = out_root / "by_file"
    by_file_dir.mkdir(exist_ok=True)
    for rel in sorted({n.file_rel for n in pg.nodes.values()}):
        safe = _safe_id(rel)
        _render_dot(file_to_dot(pg, rel), by_file_dir / f"{safe}.dot", render)

    # --- 3. Детальная схема на каждую функцию ---
    print("[3/3] Детальные схемы по функциям...")
    by_func_dir = out_root / "by_function"
    by_func_dir.mkdir(exist_ok=True)
    n_funcs = 0
    for uid, node in pg.nodes.items():
        # для детального разбора нужно тело — берём из исходников
        src = (root / node.file_rel).read_text(encoding="utf-8", errors="replace")
        rel = node.file_rel
        # найдём функцию с этим uid
        target = None
        for fn in extract_functions(src, rel):
            if fn.uid == uid:
                target = fn
                break
        if target is None:
            continue
        sub_dir = by_func_dir / _safe_id(rel)
        sub_dir.mkdir(exist_ok=True)
        title = f"{rel} :: {target.name}({target.args}) → {target.ret}  [стр. {target.start_line}]"
        try:
            fc = FunctionParser(target.body, title).build()
        except Exception as e:  # noqa: BLE001
            print(f"  [!] {uid}: {e}")
            continue
        _render_dot(flowchart_to_dot(fc),
                    sub_dir / f"{_safe_id(target.name)}_{target.start_line}.dot",
                    render)
        n_funcs += 1

    # --- Итог ---
    total_files = len({n.file_rel for n in pg.nodes.values()})
    print("\n============================================================")
    print(f"  ГОТОВО")
    print(f"  • project.dot/png               — 1 шт")
    print(f"  • by_file/*.dot/png             — {total_files} шт")
    print(f"  • by_function/**/*.dot/png      — {n_funcs} шт")
    print(f"  Папка: {out_root}")
    print("============================================================")
    return 0


# ===========================================================================
# 8. CLI/интерактив
# ===========================================================================

BANNER = r"""
============================================================
  Блок-схемы C++: проект + по файлам + по функциям
============================================================
"""


def _ask_directory() -> Path:
    default = Path(__file__).resolve().parent
    print(f"Папка по умолчанию: {default}")
    print("Введите путь к папке с .cpp файлами или нажмите Enter:")
    raw = input("> ").strip().strip('"').strip("'")
    return default if not raw else Path(raw).expanduser().resolve()


def _ask_render() -> bool:
    if not HAS_GRAPHVIZ:
        print("[i] graphviz-пакет не установлен, будут только .dot.")
        return False
    print("Рендерить PNG? [Y/n]: ", end="")
    return input().strip().lower() in ("", "y", "yes", "д", "да")


def main() -> int:
    print(BANNER)
    root = _ask_directory()
    if not root.is_dir():
        print(f"[!] Это не папка: {root}")
        return 2
    render = _ask_render()

    cpp_files = sorted(p for p in root.rglob("*")
                       if p.suffix.lower() in {".cpp", ".cc", ".cxx", ".c++"})
    if not cpp_files:
        print(f"[i] В папке {root} не найдено .cpp файлов.")
        return 0
    print(f"\nНайдено .cpp файлов: {len(cpp_files)}")

    return generate_all(root, cpp_files, render)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        traceback.print_exc()
        try:
            input("\nПроизошла ошибка. Нажмите Enter…")
        except EOFError:
            pass
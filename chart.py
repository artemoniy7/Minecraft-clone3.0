#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Генератор ОБЩЕЙ блок-схемы C++ проекта с удобной раскладкой.

Раскладка:
  • main() и его прямые вызовы  — слева-направо, слоями (BFS-уровни),
  • функции, вызываемые из более глубоких слоёв — правее,
  • "обратные"/циклические рёбра — пунктиром и без влияния на слои,
  • сироты (никто не вызывает)  — в отдельный кластер "утилиты",
  • циклы A↔B                    — в отдельный кластер "взаимные вызовы".

Запуск — из IDLE (F5) или из консоли `python chart.py`.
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


# ===========================================================================
# 0. Страховка: если Graphviz стоит, но не в PATH — добавляем сами
# ===========================================================================

_GRAPHVIZ_DIRS = [
    r"C:\Program Files\Graphviz\bin",
    r"C:\Program Files (x86)\Graphviz\bin",
    os.path.expandvars(r"%LOCALAPPDATA%\Programs\Graphviz\bin"),
    "/usr/local/bin",
    "/opt/homebrew/bin",
    "/usr/bin",
]
for _d in _GRAPHVIZ_DIRS:
    if os.path.isdir(_d) and _d not in os.environ.get("PATH", ""):
        os.environ["PATH"] = _d + os.pathsep + os.environ.get("PATH", "")


# ===========================================================================
# 1. Предобработка C++
# ===========================================================================

_RE_RAW_STRING    = re.compile(r'R"([^(]*)\((.*?)\)\1"', re.DOTALL)
_RE_BLOCK_COMMENT = re.compile(r"/\*.*?\*/", re.DOTALL)
_RE_LINE_COMMENT  = re.compile(r"//[^\n]*")
_RE_STRING        = re.compile(r'"(?:\\.|[^"\\])*"')
_RE_CHAR          = re.compile(r"'(?:\\.|[^'\\])*'")


def strip_cpp_noise(src: str) -> str:
    def _keep_newlines(m: re.Match) -> str:
        return "\n" * m.group(0).count("\n")
    src = _RE_RAW_STRING.sub(lambda m: '""' + "\n" * m.group(0).count("\n"), src)
    src = _RE_BLOCK_COMMENT.sub(_keep_newlines, src)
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
# 3. Статистика тела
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


# ===========================================================================
# 4. Вызовы
# ===========================================================================

_RE_CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")


def find_calls(body: str, known: Set[str]) -> Set[str]:
    clean = strip_cpp_noise(body)
    return {m.group(1) for m in _RE_CALL.finditer(clean) if m.group(1) in known}


# ===========================================================================
# 5. Модель проекта
# ===========================================================================

@dataclass
class FuncNode:
    id: str                     # уникальный id для graphviz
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
    # (from_id, to_id, kind) — kind: "call" | "back" | "cycle"
    edges: List[Tuple[str, str, str]] = field(default_factory=list)
    file_of: Dict[str, str] = field(default_factory=dict)
    main_id: Optional[str] = None


def _safe_id(s: str) -> str:
    return re.sub(r"[^\w]", "_", s)


def _short_args(args: str) -> str:
    parts = [p.strip() for p in args.split(",") if p.strip()]
    if len(parts) <= 3:
        return ", ".join(_last_ident(p) for p in parts)
    return ", ".join(_last_ident(p) for p in parts[:2]) + ", …"


def _last_ident(p: str) -> str:
    p = p.split("=")[0].strip()
    words = re.findall(r"[A-Za-z_]\w*", p)
    return words[-1] if words else p


def build_project_graph(root: Path, files: List[Path]) -> ProjectGraph:
    pg = ProjectGraph(title=f"Общая блок-схема: {root.name}")
    name_to_nodes: Dict[str, List[str]] = defaultdict(list)

    # 1. Собираем функции
    for cpp in files:
        try:
            src = cpp.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            print(f"[!] Не удалось прочитать {cpp}: {e}")
            continue
        rel = str(cpp.relative_to(root)).replace("\\", "/")
        for fn in extract_functions(src, rel):
            nid = f"fn_{_safe_id(rel)}__{_safe_id(fn.name)}_{fn.start_line}"
            pg.nodes[nid] = FuncNode(
                id=nid, file_rel=rel, name=fn.name, ret=fn.ret,
                args=fn.args, stats=body_stats(fn.body),
                is_main=(fn.name == "main"),
            )
            pg.file_of[nid] = rel
            name_to_nodes[fn.name].append(nid)
            if fn.name == "main":
                pg.main_id = nid

    known = set(name_to_nodes.keys())

    # 2. Рёбра вызовов
    for cpp in files:
        try:
            src = cpp.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        rel = str(cpp.relative_to(root)).replace("\\", "/")
        for fn in extract_functions(src, rel):
            caller_id = f"fn_{_safe_id(rel)}__{_safe_id(fn.name)}_{fn.start_line}"
            if caller_id not in pg.nodes:
                continue
            for callee in find_calls(fn.body, known):
                if callee == fn.name:
                    continue
                for target in name_to_nodes[callee]:
                    if target != caller_id:
                        pg.edges.append((caller_id, target, "call"))

    # 3. Разметка рёбер: обратные и циклические
    pg.edges = _classify_edges(pg)

    return pg


def _classify_edges(pg: ProjectGraph) -> List[Tuple[str, str, str]]:
    """
    Строим уровни по BFS от main() (или от источников).
    Ребро из слоя N в слой M:
      • M > N  → "call"  (вперёд),
      • M <= N → "back"  (обратное, пунктир, не влияет на раскладку).
    Взаимные пары A↔B помечаются как "cycle".
    """
    # строим adjacency
    adj: Dict[str, List[str]] = defaultdict(list)
    for a, b, _ in pg.edges:
        adj[a].append(b)

    # BFS от main или от "корней" (нет входящих)
    indeg: Dict[str, int] = {nid: 0 for nid in pg.nodes}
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

    # классификация
    result: List[Tuple[str, str, str]] = []
    mutual = set()
    edge_set = {(a, b) for a, b, _ in pg.edges}
    for a, b, _ in pg.edges:
        if (b, a) in edge_set:
            mutual.add((a, b))
            mutual.add((b, a))

    for a, b, _ in pg.edges:
        if (a, b) in mutual:
            result.append((a, b, "cycle"))
        elif level[b] > level[a]:
            result.append((a, b, "call"))
        else:
            result.append((a, b, "back"))
    return result


# ===========================================================================
# 6. Рендер общего графа в DOT с удобной раскладкой
# ===========================================================================

_FILE_COLORS = [
    "#e3f2fd", "#f3e5f5", "#e8f5e9", "#fff3e0", "#fce4ec",
    "#e0f7fa", "#f9fbe7", "#ede7f6", "#fffde7", "#efebe9",
]


def _escape(t: str) -> str:
    return t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def _badge(stats: Dict[str, int]) -> str:
    return " ".join(f"{k}×{v}" for k, v in stats.items() if v)


def project_to_dot(pg: ProjectGraph) -> str:
    L: List[str] = []
    L.append("digraph project {")

    # --- общие настройки графа ---
    L.append('  graph [')
    L.append('    rankdir=LR,')
    L.append('    fontname="Helvetica",')
    L.append('    bgcolor="white",')
    L.append('    compound=true,')
    L.append('    newrank=true,')
    L.append('    nodesep=0.30,')
    L.append('    ranksep=0.70,')
    L.append('    splines=spline')
    L.append('  ];')

    L.append('  node [fontname="Helvetica", fontsize=10, '
             'shape=box, style="filled,rounded", fillcolor="#f5f5f5", '
             'margin="0.12,0.06"];')
    L.append('  edge [fontname="Helvetica", fontsize=9, color="#546e7a", '
             'arrowsize=0.7];')
    L.append(f'  label="{_escape(pg.title)}";')
    L.append('  labelloc="t"; fontsize=16;')
    L.append("")

    # --- Разбиваем узлы на группы ---
    # 1) main
    # 2) слой 1 (вызывают main)
    # 3) слой 2 и глубже
    # 4) сироты (никто не вызывает и не вызывается)
    # 5) взаимные циклы

    indeg = {nid: 0 for nid in pg.nodes}
    outdeg = {nid: 0 for nid in pg.nodes}
    for a, b, _ in pg.edges:
        outdeg[a] = outdeg.get(a, 0) + 1
        indeg[b]  = indeg.get(b, 0) + 1

    # уровни для раскладки
    levels = _compute_levels(pg)

    cycle_nodes: Set[str] = set()
    for a, b, kind in pg.edges:
        if kind == "cycle":
            cycle_nodes.add(a); cycle_nodes.add(b)

    orphans = {nid for nid in pg.nodes
               if indeg[nid] == 0 and outdeg[nid] == 0
               and nid != pg.main_id}

    # порядок отрисовки кластеров
    def _by_level(nid: str) -> int:
        return levels.get(nid, 99)

    # кластеры по файлам, но с сортировкой функций по уровню
    files_sorted = sorted(pg.nodes.values(), key=lambda n: (n.file_rel, _by_level(n.id)))

    # группируем по файлам для кластеров
    by_file: Dict[str, List[FuncNode]] = defaultdict(list)
    for n in files_sorted:
        by_file[n.file_rel].append(n)

    # ---- 1. Кластер с main и его поддеревом ----
    L.append('  subgraph cluster_flow {')
    L.append('    label="Основной поток";')
    L.append('    style="rounded,filled"; fillcolor="#fafafa"; color="#90a4ae";')
    L.append('    fontsize=13;')
    L.append("")

    for i, (rel, funcs) in enumerate(sorted(by_file.items())):
        color = _FILE_COLORS[i % len(_FILE_COLORS)]
        L.append(f'    subgraph cluster_file_{_safe_id(rel)} {{')
        L.append(f'      label="{_escape(rel)}";')
        L.append(f'      style="filled"; fillcolor="{color}"; '
                 f'color="#b0bec5"; fontsize=11;')
        L.append("")
        for fn in funcs:
            if fn.id in orphans or fn.id in cycle_nodes:
                continue
            L.append(_node_line(fn))
        L.append("    }")
        L.append("")

    L.append("  }")
    L.append("")

    # ---- 2. Кластер "взаимные вызовы" ----
    if cycle_nodes:
        L.append('  subgraph cluster_cycles {')
        L.append('    label="Взаимные / рекурсивные вызовы";')
        L.append('    style="rounded,filled"; fillcolor="#fff8e1"; color="#ffb300";')
        L.append('    fontsize=12;')
        L.append("")
        for nid in sorted(cycle_nodes):
            L.append(_node_line(pg.nodes[nid], indent="    "))
        L.append("  }")
        L.append("")

    # ---- 3. Кластер "сироты" ----
    if orphans:
        L.append('  subgraph cluster_orphans {')
        L.append('    label="Утилиты / не вызываются";')
        L.append('    style="rounded,filled"; fillcolor="#eceff1"; color="#78909c";')
        L.append('    fontsize=12;')
        L.append("")
        for nid in sorted(orphans):
            L.append(_node_line(pg.nodes[nid], indent="    "))
        L.append("  }")
        L.append("")

    # ---- 4. Явное выравнивание main и слоя 1 в одну линию ----
    if pg.main_id:
        L.append(f'  {{ rank=same; {pg.main_id}; }}')
    layer1 = [nid for nid, lv in levels.items() if lv == 1]
    if layer1:
        L.append("  { rank=same; " + "; ".join(sorted(layer1)) + "; }")
    layer2 = [nid for nid, lv in levels.items() if lv == 2]
    if layer2:
        L.append("  { rank=same; " + "; ".join(sorted(layer2)) + "; }")
    L.append("")

    # ---- 5. Рёбра ----
    for a, b, kind in pg.edges:
        if kind == "call":
            L.append(f'  {a} -> {b} [color="#37474f"];')
        elif kind == "cycle":
            L.append(f'  {a} -> {b} [color="#ef6c00", style="dashed", '
                     f'constraint=false];')
        else:  # back
            L.append(f'  {a} -> {b} [color="#b0bec5", style="dotted", '
                     f'constraint=false];')
    L.append("}")
    return "\n".join(L)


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
    return (f'{indent}{fn.id} [shape={shape}, style="filled,rounded", '
            f'fillcolor="{fill}", label="{label}"];')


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
# 7. Запуск
# ===========================================================================

BANNER = r"""
============================================================
  Общая блок-схема C++ проекта (удобная раскладка)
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
    pg = build_project_graph(root, cpp_files)

    total_funcs = len(pg.nodes)
    n_calls = sum(1 for _, _, k in pg.edges if k == "call")
    n_back  = sum(1 for _, _, k in pg.edges if k == "back")
    n_cycle = sum(1 for _, _, k in pg.edges if k == "cycle")

    print(f"Функций: {total_funcs}")
    print(f"Связей: {n_calls} обычных, {n_back} обратных, {n_cycle} циклических")
    if pg.main_id:
        print("Точка входа main() найдена.")

    dot_src = project_to_dot(pg)

    out_dir = root / "flowcharts"
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / "project.dot").write_text(dot_src, encoding="utf-8")
    print(f"\n[+] {out_dir / 'project.dot'}")

    if render:
        try:
            graphviz.Source(dot_src).render(
                filename="project", directory=str(out_dir),
                format="png", cleanup=True,
            )
            print(f"[+] {out_dir / 'project.png'}")
        except Exception as e:  # noqa: BLE001
            print(f"[!] PNG не сделан: {e}")

    print("\n============================================================")
    print("  ГОТОВО")
    print(f"  Результаты: {out_dir}")
    print("============================================================")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception:
        traceback.print_exc()
        try:
            input("\nПроизошла ошибка. Нажмите Enter…")
        except EOFError:
            pass
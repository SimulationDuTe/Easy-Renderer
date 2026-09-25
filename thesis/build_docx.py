# -*- coding: utf-8 -*-
"""由 EasyRenderer毕业设计论文.md 生成 Word 文档。

【这个文件是有用的，不要删】没有它就无法重新生成 docx。

结构：第 1 节封面（无页码）→ 第 2 节目录（无页码）→ 第 3 节正文（页码从 1 开始）。

目录：文档中放置一个 TOC 域，并预先填入静态目录（标题 + 点线 + 页码）作为域结果，
      所以打开即可见；在 Word 中按 F9 可刷新为 Word 的精确分页。
页码由排版模拟估算，行高按 Word 的“1.5 倍行距 = 1.15×字号×1.5”标定。
"""
import math
import os
import re

from docx import Document
from docx.enum.section import WD_SECTION, WD_ORIENT
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_TAB_ALIGNMENT, WD_TAB_LEADER
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Cm, Pt, RGBColor

try:
    from PIL import Image
except Exception:
    Image = None

BASE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(BASE, "EasyRenderer毕业设计论文.md")
OUT = os.path.join(BASE, "EasyRenderer毕业设计论文.docx")
FIG_MAX_W = Cm(14.0)
FIG_MAX_H_CM = 20.5          # 正文区高 24.6cm，留出图题与段距
LAND_W_CM = 25.0             # 横向页的可用宽度

# 内容密集、竖排会看不清的图：单独放在一页横向页上
LANDSCAPE_FIGS = {
    "figures/fig_class.png",
}

SONG, HEI, MONO, WEST = "宋体", "黑体", "Consolas", "Times New Roman"
CJK = re.compile(r"[\u2e80-\u9fff\uff00-\uffef\u3000-\u303f]")

# ============================================================ 排版度量（pt）
LINE_FACTOR = 1.15                                  # Word 单倍行距 ≈ 1.15 × 字号
PAGE_TEXT_H = (29.7 - 2.54 * 2) / 2.54 * 72.0       # 正文区高度 ≈ 697.8 pt
TEXT_W = (21.0 - 3.0 - 2.6) / 2.54 * 72.0           # 正文区宽度 ≈ 436.5 pt
CHARS_PER_LINE = TEXT_W / 12.0                      # ≈ 36.4 个汉字 / 行
FIG_W_PT = 14.0 / 2.54 * 72.0                       # 插图宽度 ≈ 396.9 pt


def lh(size, spacing):
    return size * LINE_FACTOR * spacing


def text_units(s):
    return sum(1.0 if CJK.match(ch) else 0.5 for ch in s)


def est_lines(s, indent=0.0):
    return max(1, int(math.ceil((text_units(s) + indent) / CHARS_PER_LINE)))


# ============================================================ Markdown 解析
IMG_RE = re.compile(r"^!\[图\]\((.*?)\)$")
CAP_RE = re.compile(r"^\*\*(图\s*\d+-\d+.*?|表\s*\d+-\d+.*?)\*\*$")


def is_sep(cells):
    return all(re.fullmatch(r":?-{2,}:?", c or "-") for c in cells)


def parse_blocks(lines):
    blocks, i, n = [], 0, len(lines)
    while i < n:
        s = lines[i].strip()
        if not s or s == "---" or s.startswith(">"):
            i += 1
            continue
        if s.startswith("```"):
            i += 1
            buf = []
            while i < n and not lines[i].strip().startswith("```"):
                buf.append(lines[i].rstrip())
                i += 1
            i += 1
            blocks.append({"t": "code", "lines": buf})
            continue
        m = IMG_RE.match(s)
        if m:
            path, caption, j = m.group(1).strip(), "", i + 1
            while j < n and not lines[j].strip():
                j += 1
            if j < n and CAP_RE.match(lines[j].strip()) and lines[j].strip().startswith("**图"):
                caption = lines[j].strip()[2:-2]
                i = j + 1
            else:
                i += 1
            blocks.append({"t": "fig", "path": path, "caption": caption})
            continue
        mc = CAP_RE.match(s)
        if mc and s.startswith("**表"):
            caption, i = s[2:-2], i + 1
            while i < n and not lines[i].strip():
                i += 1
            rows = []
            while i < n and lines[i].strip().startswith("|"):
                cells = [c.strip() for c in lines[i].strip().strip("|").split("|")]
                if not is_sep(cells):
                    rows.append(cells)
                i += 1
            blocks.append({"t": "tab", "caption": caption, "rows": rows})
            continue
        if s.startswith("### "):
            blocks.append({"t": "h", "level": 3, "text": s[4:].strip()})
            i += 1
            continue
        if s.startswith("## "):
            blocks.append({"t": "h", "level": 2, "text": s[3:].strip()})
            i += 1
            continue
        if s.startswith("#@"):
            blocks.append({"t": "h", "level": 1, "text": s[2:].strip(), "nolist": True})
            i += 1
            continue
        if s.startswith("# "):
            title = s[2:].strip()
            # 章标题都以数字编号开头（如“1 设计背景”）；文首的文档大标题不带编号，跳过
            if re.match(r"^\d", title):
                blocks.append({"t": "h", "level": 1, "text": title})
            i += 1
            continue
        if s.startswith("- "):
            blocks.append({"t": "p", "text": s[2:].strip(), "bullet": True})
            i += 1
            continue
        if re.match(r"^\d+\.\s", s):
            blocks.append({"t": "p", "text": re.sub(r"^\d+\.\s", "", s), "bullet": True})
            i += 1
            continue
        if s.startswith("|"):
            rows = []
            while i < n and lines[i].strip().startswith("|"):
                cells = [c.strip() for c in lines[i].strip().strip("|").split("|")]
                if not is_sep(cells):
                    rows.append(cells)
                i += 1
            blocks.append({"t": "tab", "caption": "", "rows": rows})
            continue
        blocks.append({"t": "p", "text": s})
        i += 1
    return blocks


# ============================================================ 高度估算
def fig_height(path):
    p = os.path.normpath(os.path.join(BASE, path))
    if Image is None or not os.path.exists(p):
        return FIG_W_PT * 0.6
    with Image.open(p) as im:
        w, h = im.size
    return FIG_W_PT * h / max(1, w)


def fit_size_cm(rel_path, max_w_cm=14.0, max_h_cm=FIG_MAX_H_CM):
    """按宽高双重上限算出插图的实际显示尺寸（cm），避免竖长条图溢出页面。"""
    p = os.path.normpath(os.path.join(BASE, rel_path))
    if Image is None or not os.path.exists(p):
        return max_w_cm, max_w_cm * 0.6
    with Image.open(p) as im:
        w, h = im.size
    w_cm = max_w_cm
    h_cm = w_cm * h / max(1, w)
    if h_cm > max_h_cm:
        h_cm = max_h_cm
        w_cm = h_cm * w / max(1, h)
    return w_cm, h_cm


def cm_to_pt(cm):
    return cm / 2.54 * 72.0


def table_height(rows):
    if not rows:
        return 0.0
    cols = max(len(r) for r in rows)
    col_w = TEXT_W / cols
    per_line = max(5.0, col_w / 10.5)
    total = 0.0
    for row in rows:
        lines = 1
        for c in row:
            lines = max(lines, int(math.ceil(text_units(c) / per_line)))
        total += lines * lh(10.5, 1.15) + 4.0
    return total


def block_height(b):
    if b["t"] == "h":
        size = {1: 16.0, 2: 14.0, 3: 12.0}[b["level"]]
        before, after = {1: (18, 12), 2: (12, 8), 3: (8, 6)}[b["level"]]
        return before + lh(size, 1.5) + after
    if b["t"] == "p":
        extra = 0 if b.get("bullet") else 2
        return est_lines(b["text"], extra) * lh(12, 1.5)
    if b["t"] == "code":
        return 12 + len(b["lines"]) * lh(9, 1.05) + 12
    if b["t"] == "fig":
        if b["path"] in LANDSCAPE_FIGS:
            return PAGE_TEXT_H          # 独占一个横向页
        _, h_cm = fit_size_cm(b["path"])
        return 6 + cm_to_pt(h_cm) + lh(10.5, 1.5) + 10
    if b["t"] == "tab":
        cap = (10 + lh(10.5, 1.5) + 4) if b["caption"] else 0
        return cap + table_height(b["rows"]) + 6
    return 0.0


def paginate(blocks):
    page, y = 1, 0.0
    pages = {}
    first_h1_seen = False
    for idx, b in enumerate(blocks):
        h = block_height(b)
        if b["t"] == "h" and b["level"] == 1:
            if first_h1_seen or y > 0:
                page += 1
                y = 0.0
            first_h1_seen = True
        elif b["t"] == "fig" and b["path"] in LANDSCAPE_FIGS:
            if y > 0:
                page += 1
            pages[idx] = page
            page += 1
            y = 0.0
            continue
        elif y + h > PAGE_TEXT_H and y > 0:
            page += 1
            y = 0.0
        pages[idx] = page
        y += h
    return pages


# ============================================================ 字体与段落
def set_run_font(run, size, ea=SONG, ascii_font=WEST, bold=False, color=None):
    run.font.size = Pt(size)
    run.bold = bold
    if color:
        run.font.color.rgb = RGBColor(*color)
    run.font.name = ascii_font
    rPr = run._element.get_or_add_rPr()
    rFonts = rPr.find(qn("w:rFonts"))
    if rFonts is None:
        rFonts = OxmlElement("w:rFonts")
        rPr.append(rFonts)
    rFonts.set(qn("w:ascii"), ascii_font)
    rFonts.set(qn("w:hAnsi"), ascii_font)
    rFonts.set(qn("w:eastAsia"), ea)


def set_para_fmt(p, indent_chars=0, line_spacing=1.5, before=0, after=0,
                 align=WD_ALIGN_PARAGRAPH.LEFT):
    pf = p.paragraph_format
    pf.line_spacing = line_spacing
    pf.space_before = Pt(before)
    pf.space_after = Pt(after)
    pf.alignment = align
    pPr = p._element.get_or_add_pPr()
    ind = pPr.find(qn("w:ind"))
    if ind is None:
        ind = OxmlElement("w:ind")
        pPr.append(ind)
    if indent_chars:
        ind.set(qn("w:firstLineChars"), str(int(indent_chars * 100)))
        ind.set(qn("w:firstLine"), str(int(indent_chars * 240)))
    else:
        ind.set(qn("w:firstLineChars"), "0")
        ind.set(qn("w:firstLine"), "0")


def disable_autonumber(p):
    """显式写入 numId=0，杜绝 Word 把段首的 [1] 之类当成分组编号或列表号。"""
    pPr = p._element.get_or_add_pPr()
    numPr = OxmlElement("w:numPr")
    ilvl = OxmlElement("w:ilvl"); ilvl.set(qn("w:val"), "0")
    numId = OxmlElement("w:numId"); numId.set(qn("w:val"), "0")
    numPr.append(ilvl); numPr.append(numId)
    pPr.append(numPr)


def shade(paragraph, fill="F2F2F2"):
    pPr = paragraph._element.get_or_add_pPr()
    shd = OxmlElement("w:shd")
    shd.set(qn("w:val"), "clear")
    shd.set(qn("w:color"), "auto")
    shd.set(qn("w:fill"), fill)
    pPr.append(shd)


INLINE_RE = re.compile(r"(\*\*.+?\*\*|`[^`]+`)")


def add_inline(p, text, size=12, ea=SONG):
    for part in INLINE_RE.split(text):
        if not part:
            continue
        if part.startswith("**") and part.endswith("**") and len(part) > 4:
            set_run_font(p.add_run(part[2:-2]), size, ea=ea, bold=True)
        elif part.startswith("`") and part.endswith("`") and len(part) > 2:
            set_run_font(p.add_run(part[1:-1]), size - 0.5, ea=ea, ascii_font=MONO)
        else:
            set_run_font(p.add_run(part), size, ea=ea)


# ============================================================ 文档骨架
def set_margins(sec):
    sec.page_width = Cm(21.0)
    sec.page_height = Cm(29.7)
    sec.top_margin = Cm(2.54)
    sec.bottom_margin = Cm(2.54)
    sec.left_margin = Cm(3.0)
    sec.right_margin = Cm(2.6)


def add_landscape_section(doc):
    sec = doc.add_section(WD_SECTION.NEW_PAGE)
    sec.orientation = WD_ORIENT.LANDSCAPE
    sec.page_width, sec.page_height = Cm(29.7), Cm(21.0)
    sec.top_margin = Cm(2.2)
    sec.bottom_margin = Cm(2.2)
    sec.left_margin = Cm(2.4)
    sec.right_margin = Cm(2.4)
    return sec


def add_portrait_section(doc):
    sec = doc.add_section(WD_SECTION.NEW_PAGE)
    sec.orientation = WD_ORIENT.PORTRAIT
    set_margins(sec)
    return sec


def field_run(paragraph, kind, instr=None):
    run = paragraph.add_run()
    set_run_font(run, 12, ea=SONG)
    if kind == "begin":
        el = OxmlElement("w:fldChar"); el.set(qn("w:fldCharType"), "begin")
    elif kind == "instr":
        el = OxmlElement("w:instrText"); el.set(qn("xml:space"), "preserve"); el.text = instr
    elif kind == "separate":
        el = OxmlElement("w:fldChar"); el.set(qn("w:fldCharType"), "separate")
    else:
        el = OxmlElement("w:fldChar"); el.set(qn("w:fldCharType"), "end")
    run._r.append(el)
    return run


def page_field(paragraph):
    paragraph.alignment = WD_ALIGN_PARAGRAPH.CENTER
    run = paragraph.add_run()
    f1 = OxmlElement("w:fldChar"); f1.set(qn("w:fldCharType"), "begin")
    it = OxmlElement("w:instrText"); it.set(qn("xml:space"), "preserve"); it.text = "PAGE"
    f2 = OxmlElement("w:fldChar"); f2.set(qn("w:fldCharType"), "end")
    run._r.append(f1); run._r.append(it); run._r.append(f2)
    set_run_font(run, 10.5, ea=SONG)


def restart_numbering(sec):
    el = OxmlElement("w:pgNumType")
    el.set(qn("w:start"), "1")
    cols = sec._sectPr.find(qn("w:cols"))
    (cols.addprevious(el) if cols is not None else sec._sectPr.append(el))


def build_empty_doc():
    doc = Document()
    st = doc.styles["Normal"]
    st.font.name = WEST
    st.font.size = Pt(12)
    st.element.rPr.rFonts.set(qn("w:eastAsia"), SONG)
    set_margins(doc.sections[0])
    settings = doc.settings.element
    uf = OxmlElement("w:updateFields")
    uf.set(qn("w:val"), "true")
    compat = settings.find(qn("w:compat"))
    (compat.addprevious(uf) if compat is not None else settings.append(uf))
    return doc


def add_cover(doc):
    def line(text, size, ea=HEI, bold=True, before=0, after=0, spacing=1.5):
        p = doc.add_paragraph()
        set_para_fmt(p, 0, spacing, before, after, WD_ALIGN_PARAGRAPH.CENTER)
        set_run_font(p.add_run(text), size, ea=ea, bold=bold)

    line("", 12, spacing=1.0)
    line("学生毕业设计", 26, after=6, spacing=1.2)
    line("成  果", 26, after=60, spacing=1.2)
    fields = [("课题名称", "基于CPU的3D模型渲染的设计与实现"),
              ("姓　　名", "厉凯"), ("学　　号", "202415410401"), ("班　　级", "软件2404"),
              ("专　　业", "软件技术"), ("院　　部", "软件学院"), ("指导教师", "周庆平")]
    table = doc.add_table(rows=len(fields), cols=2)
    table.alignment = WD_TABLE_ALIGNMENT.CENTER
    for i, (k, v) in enumerate(fields):
        c0, c1 = table.rows[i].cells
        c0.width, c1.width = Cm(3.2), Cm(9.5)
        p0 = c0.paragraphs[0]
        set_para_fmt(p0, 0, 1.5, 3, 3, WD_ALIGN_PARAGRAPH.RIGHT)
        set_run_font(p0.add_run(k), 14, ea=HEI, bold=True)
        p1 = c1.paragraphs[0]
        set_para_fmt(p1, 0, 1.5, 3, 3, WD_ALIGN_PARAGRAPH.CENTER)
        r1 = p1.add_run(v if v else "　　　　　　　　　　　　　")
        set_run_font(r1, 14, ea=SONG)
        if not v:
            r1.underline = True
    line("", 12, spacing=1.0)
    line("年　　月　　日", 14, ea=SONG, bold=False, before=48)


def add_toc(doc, blocks, pages):
    p = doc.add_paragraph()
    set_para_fmt(p, 0, 1.5, 0, 12, WD_ALIGN_PARAGRAPH.CENTER)
    set_run_font(p.add_run("目　　录"), 18, ea=HEI, bold=True)

    p0 = doc.add_paragraph()
    set_para_fmt(p0, 0, 1.0, 0, 0)
    field_run(p0, "begin")
    field_run(p0, "instr", instr='TOC \\o "1-3" \\h \\z \\u')
    field_run(p0, "separate")

    for idx, b in enumerate(blocks):
        if b["t"] != "h":
            continue
        level = b["level"]
        e = doc.add_paragraph()
        set_para_fmt(e, 0, 1.5, 2, 2, WD_ALIGN_PARAGRAPH.LEFT)
        if level > 1:
            e.paragraph_format.left_indent = Cm((level - 1) * 0.42)
        e.paragraph_format.tab_stops.add_tab_stop(Cm(15.4), WD_TAB_ALIGNMENT.RIGHT,
                                                  WD_TAB_LEADER.DOTS)
        set_run_font(e.add_run(b["text"]), 12, ea=HEI if level == 1 else SONG,
                     bold=(level == 1))
        set_run_font(e.add_run("\t" + str(pages.get(idx, 1))), 12,
                     ea=SONG, bold=(level == 1))

    p1 = doc.add_paragraph()
    set_para_fmt(p1, 0, 1.0, 0, 0)
    field_run(p1, "end")


# ============================================================ 正文渲染
def add_heading(doc, text, level):
    p = doc.add_paragraph()
    if level == 1:
        set_para_fmt(p, 0, 1.5, 18, 12, WD_ALIGN_PARAGRAPH.CENTER)
        size = 16
    elif level == 2:
        set_para_fmt(p, 0, 1.5, 12, 8, WD_ALIGN_PARAGRAPH.LEFT)
        size = 14
    else:
        set_para_fmt(p, 0, 1.5, 8, 6, WD_ALIGN_PARAGRAPH.LEFT)
        size = 12
    set_run_font(p.add_run(text), size, ea=HEI, bold=True)
    p.style = doc.styles["Heading %d" % level]


def add_caption(doc, text, before=6, after=6):
    p = doc.add_paragraph()
    set_para_fmt(p, 0, 1.5, before, after, WD_ALIGN_PARAGRAPH.CENTER)
    set_run_font(p.add_run(text), 10.5, ea=SONG)


REF_RE = re.compile(r"^\[\d+\]")


def render_blocks(doc, blocks):
    stats = {"fig": 0, "missing": 0, "tab": 0, "ref": 0}
    first_h1 = True
    for b in blocks:
        if b["t"] == "h":
            if b["level"] == 1 and not first_h1:
                doc.add_page_break()
            first_h1 = False
            add_heading(doc, b["text"], b["level"])
        elif b["t"] == "p":
            p = doc.add_paragraph()
            if b.get("bullet"):
                set_para_fmt(p, 0, 1.5, 0, 0, WD_ALIGN_PARAGRAPH.LEFT)
                p.paragraph_format.left_indent = Cm(0.74)
                p.paragraph_format.first_line_indent = Cm(-0.37)
                set_run_font(p.add_run("● "), 10.5)
                add_inline(p, b["text"])
            else:
                set_para_fmt(p, 2, 1.5, 0, 0, WD_ALIGN_PARAGRAPH.JUSTIFY)
                add_inline(p, b["text"])
            if REF_RE.match(b["text"]):
                p.paragraph_format.first_line_indent = Cm(-0.74)
                p.paragraph_format.left_indent = Cm(0.74)
                disable_autonumber(p)
                stats["ref"] += 1
        elif b["t"] == "code":
            p = doc.add_paragraph()
            set_para_fmt(p, 0, 1.05, 6, 6, WD_ALIGN_PARAGRAPH.LEFT)
            p.paragraph_format.left_indent = Cm(0.75)
            shade(p)
            for i, ln in enumerate(b["lines"]):
                if i:
                    p.add_run().add_break()
                set_run_font(p.add_run(ln.replace("\t", "    ")), 9, ascii_font=MONO)
        elif b["t"] == "fig":
            path = os.path.normpath(os.path.join(BASE, b["path"]))
            landscape = b["path"] in LANDSCAPE_FIGS
            if landscape:
                add_landscape_section(doc)
            p = doc.add_paragraph()
            if os.path.exists(path):
                set_para_fmt(p, 0, 1.0, 6, 3, WD_ALIGN_PARAGRAPH.CENTER)
                w_cm, _ = fit_size_cm(b["path"], LAND_W_CM if landscape else 14.0,
                                      FIG_MAX_H_CM)
                p.add_run().add_picture(path, width=Cm(w_cm))
                stats["fig"] += 1
            else:
                set_para_fmt(p, 0, 1.5, 6, 6, WD_ALIGN_PARAGRAPH.CENTER)
                set_run_font(p.add_run("[缺失图片：%s]" % b["path"]), 10.5,
                             color=(0xC0, 0, 0))
                stats["missing"] += 1
            add_caption(doc, b["caption"], before=0, after=10)
            if landscape:
                add_portrait_section(doc)
        elif b["t"] == "tab":
            if b["caption"]:
                add_caption(doc, b["caption"], before=10, after=4)
            rows = b["rows"]
            if rows:
                cols = max(len(r) for r in rows)
                t = doc.add_table(rows=len(rows), cols=cols)
                t.style = "Table Grid"
                t.alignment = WD_TABLE_ALIGNMENT.CENTER
                for i, row in enumerate(rows):
                    for j in range(cols):
                        cell = t.cell(i, j)
                        cell.text = ""
                        cp = cell.paragraphs[0]
                        set_para_fmt(cp, 0, 1.15, 1, 1,
                                     WD_ALIGN_PARAGRAPH.CENTER if i == 0
                                     else WD_ALIGN_PARAGRAPH.LEFT)
                        add_inline(cp, row[j] if j < len(row) else "", size=10.5)
                        for r in cp.runs:
                            r.font.size = Pt(10.5)
                            if i == 0:
                                r.bold = True
                sp = doc.add_paragraph()
                set_para_fmt(sp, 0, 1.0, 0, 6)
            stats["tab"] += 1
    return stats


def main():
    lines = open(SRC, encoding="utf-8").read().split("\n")
    blocks = parse_blocks(lines)
    pages = paginate(blocks)

    doc = build_empty_doc()
    add_cover(doc)

    sec_toc = doc.add_section(WD_SECTION.NEW_PAGE)
    set_margins(sec_toc)
    sec_toc.footer.is_linked_to_previous = False
    add_toc(doc, blocks, pages)

    sec_body = doc.add_section(WD_SECTION.NEW_PAGE)
    set_margins(sec_body)
    sec_body.footer.is_linked_to_previous = False
    page_field(sec_body.footer.paragraphs[0])
    restart_numbering(sec_body)

    st = render_blocks(doc, blocks)
    doc.save(OUT)

    print("块：标题 %d，正文段 %d，图 %d（缺失 %d），表 %d，参考文献条 %d"
          % (sum(1 for b in blocks if b["t"] == "h"),
             sum(1 for b in blocks if b["t"] == "p"),
             st["fig"], st["missing"], st["tab"], st["ref"]))
    print("估算正文页数：%d" % (max(pages.values()) if pages else 0))
    print("输出：%s" % OUT)


if __name__ == "__main__":
    main()

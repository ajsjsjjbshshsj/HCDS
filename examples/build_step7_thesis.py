"""Typeset the thesis manuscript (UTF-8) with python-docx. No experiment reruns."""
from pathlib import Path
import argparse
import re

from docx import Document
from docx.enum.table import WD_CELL_VERTICAL_ALIGNMENT
from docx.enum.text import WD_ALIGN_PARAGRAPH as Align, WD_TAB_ALIGNMENT
from docx.oxml import OxmlElement
from docx.oxml.ns import qn
from docx.shared import Mm, Pt, RGBColor

DIR = Path(__file__).resolve().parents[1] / "docs" / "step7"
INK, NAVY, GRAY = "17242F", "1B4361", "466276"
WIDTH = 162
# Relative column widths for the manuscript's six tables and reproducibility appendix.
COLUMNS = ((27, 24, 37, 12), (19, 55, 13, 13), (18, 17, 21, 16, 14, 14),
           (42, 29, 29), (29, 20, 20, 31), (37, 21, 21, 21), (32, 68))


def tag(name, **attributes):
    e = OxmlElement("w:" + name)
    for key, value in attributes.items():
        e.set(qn("w:" + key), value)
    return e


def write(p, content, size=11.5, color=INK, bold=False, sans=False):
    for i, value in enumerate(content.split("**")):
        if not value:
            continue
        run = p.add_run(value)
        run.font.name = "Calibri" if sans else "Times New Roman"
        run.font.size = Pt(size)
        run.font.color.rgb = RGBColor.from_string(color)
        run.font.bold = bold or bool(i % 2)
        run.font.underline = False
        run._element.get_or_add_rPr().rFonts.set(qn("w:eastAsia"),
            "微软雅黑" if sans or run.bold else "宋体")


def layout(p, spacing, before=0, after=0, align=Align.LEFT):
    fmt = p.paragraph_format
    fmt.line_spacing = Pt(spacing)
    fmt.space_before, fmt.space_after = Pt(before), Pt(after)
    fmt.alignment = align
    p._p.get_or_add_pPr().append(tag("snapToGrid", val="0"))
    return fmt


def prepare():
    doc = Document()
    doc.core_properties.title = "面向异构集群的拓扑感知计算与通信协同 DAG 调度算法研究"
    doc.core_properties.subject = "多级安全剪枝与通信次序偏差"
    doc.core_properties.author = "HCDS"
    doc.core_properties.last_modified_by = "HCDS"
    doc.core_properties.comments = ""
    s = doc.sections[0]
    s.page_width, s.page_height = Mm(210), Mm(297)
    s.left_margin = s.right_margin = s.top_margin = s.bottom_margin = Mm(24)
    s.header_distance, s.footer_distance = Mm(12), Mm(12)
    for style in ["Title", "Heading 1", "Heading 2"]:
        st = doc.styles[style]
        for child in st.element.get_or_add_pPr().findall(qn("w:pBdr")):
            child.getparent().remove(child)
        st.font.color.rgb = RGBColor.from_string("000000")
    for p, left, right in [(s.header.paragraphs[0], "HCDS    /    异构集群 DAG 调度", "本科毕业论文初稿"),
                           (s.footer.paragraphs[0], "多级安全剪枝与通信次序偏差", "")]:
        p.style = "Normal"
        layout(p, 15).tab_stops.add_tab_stop(Mm(WIDTH - 1), WD_TAB_ALIGNMENT.RIGHT)
        write(p, left + "\t" + right, 9, GRAY, sans=True)
    p._p.append(tag("fldSimple", instr="PAGE"))
    return doc


def table(doc, lines, idx):
    rows = [[c.strip() for c in line.strip("|").split("|")] for line in lines]
    widths = COLUMNS[idx]
    if any(len(r) != len(widths) for r in rows) or not all(s == "---" for s in rows[1]):
        raise ValueError(f"Check table {idx + 1} shape or separator")
    rows.pop(1)
    t = doc.add_table(rows=len(rows), cols=len(widths))
    t.autofit = False
    for column, size in zip(t.columns, widths):
        column.width = Mm(size * WIDTH / 100)
    for i, values in enumerate(rows):
        for j, (cell, text) in enumerate(zip(t.rows[i].cells, values)):
            cell.width = Mm(widths[j] * WIDTH / 100)
            cell.vertical_alignment = WD_CELL_VERTICAL_ALIGNMENT.CENTER
            shade = "234963" if not i else ("ECF2F5" if i % 2 else "F8FAFC")
            cell._tc.get_or_add_tcPr().append(tag("shd", fill=shade))
            p = cell.paragraphs[0]
            align = Align.LEFT if j == 0 or idx == 6 or (idx == 1 and j == 1) else Align.CENTER
            layout(p, 14.5, 3, 3, align)
            write(p, text, 9.5, "FFFFFF" if not i else INK, i == 0, True)


def typeset(path):
    doc = prepare()
    pages = (DIR / "thesis.md").read_text(encoding="utf-8").split("<!-- page -->")
    count = 0
    for n, page in enumerate(pages):
        for i, block in enumerate(page.strip().split("\n\n")):
            if block.startswith("|"):
                table(doc, block.splitlines(), count)
                count += 1
            elif block.startswith("#"):
                mark, title = block.split(" ", 1)
                level = len(mark) - 1
                p = doc.add_heading("", level=level)
                layout(p, [31, 26, 21][level], 0 if not i else 7, 11 if level < 2 else 5,
                       Align.CENTER if not level or title == "摘　要" else Align.LEFT)
                if not i and n:
                    p.paragraph_format.page_break_before = True
                if not level:
                    title = title.replace("计算与通信", "\n计算与通信")
                write(p, title, [20, 16, 13][level], NAVY if level else "000000", True, True)
            elif block.startswith("!["):
                caption, image = re.fullmatch(r"!\[(.+)]\((.+)\)", block).groups()
                p = doc.add_paragraph()
                fmt = layout(p, 10, 5, 0, Align.CENTER)
                fmt.line_spacing = 1.0
                fmt.keep_with_next = True
                p.add_run().add_picture(str(DIR / image), width=Mm(WIDTH))
                note(doc, caption)
            elif re.match(r"表 \d", block):
                note(doc, block)
            elif block.startswith("> "):
                p = doc.add_paragraph()
                layout(p, 20, 3, 8, Align.CENTER)
                write(p, block[2:], 11, NAVY, sans=(n == 0))
            else:
                p = doc.add_paragraph()
                ref = block.startswith("[")
                spacing = 16 if ref else (22 if n == 1 else 20)
                fmt = layout(p, spacing, 2, 6, Align.LEFT if n == 1 or ref else Align.JUSTIFY)
                if ref:
                    fmt.left_indent, fmt.first_line_indent = Pt(16), Pt(-16)
                elif not block.startswith("**") and n != 1:
                    fmt.first_line_indent = Pt(23)
                write(p, block, 10.5 if ref else (12 if n == 1 else 11.5))
    if count != len(COLUMNS):
        raise ValueError("Tables and layout configuration are out of sync")
    doc.save(path)
    print(f"{path}: {len(pages)} sections, {len(doc.tables)} tables, {len(doc.inline_shapes)} figures")


def note(doc, caption):
    p = doc.add_paragraph()
    layout(p, 15.5, 4, 8, Align.CENTER)
    write(p, caption, 9.5, GRAY, sans=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=DIR / "thesis.docx")
    typeset(parser.parse_args().output)

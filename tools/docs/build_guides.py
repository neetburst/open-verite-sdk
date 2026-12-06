#!/usr/bin/env python3
"""Build the two SDK programming guides from their chapter sources and headers."""

import argparse
import html
import re
from pathlib import Path

from reportlab.lib import colors
from reportlab.lib.pagesizes import letter
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import (
    BaseDocTemplate, Frame, PageTemplate, Paragraph, Preformatted,
)


ROOT = Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = letter
LEFT, RIGHT = 138.1, 502.0
TOP, BOTTOM = 29.0, 27.0
BODY_WIDTH = RIGHT - LEFT
CATALOG = {
    "OpenSpeedy3D": (
        "32-bit DOS and the Watcom OMF library",
        ("openspeedy3d/include/spd3d/spd3d.h", "openspeedy3d/include/vlib/vlib.h"),
        "openspeedy3d.md",
    ),
    "OpenRRedline": (
        "32-bit Windows and the April 1997 DLL interface",
        ("openrredline/include/openrredline/verite.h", "openrredline/include/openrredline/redline.h"),
        "openrredline.md",
    ),
}


def register_fonts(directory):
    """Use the Windows faces used in the original guide, plus its PDF core Times face."""
    fonts = {
        "Arial": "arial.ttf",
        "ArialBold": "arialbd.ttf",
        "TNR": "times.ttf",
        "TNRBold": "timesbd.ttf",
        "TNRItalic": "timesi.ttf",
        "CourierNew": "cour.ttf",
        "CourierNewBold": "courbd.ttf",
    }
    for name, file in fonts.items():
        pdfmetrics.registerFont(TTFont(name, str(directory / file)))
    pdfmetrics.registerFontFamily("TNR", normal="TNR", bold="TNRBold", italic="TNRItalic", boldItalic="TNRBold")
    pdfmetrics.registerFontFamily("CourierNew", normal="CourierNew", bold="CourierNewBold")


STYLES = {
    "body": ParagraphStyle("Body", fontName="Times-Roman", fontSize=10.6, leading=12.48, spaceAfter=10.56),
    "chapter": ParagraphStyle("Chapter", fontName="ArialBold", fontSize=11.5, leading=13.0,
                              spaceBefore=19.2, spaceAfter=10.56, keepWithNext=True),
    "section": ParagraphStyle("Section", fontName="ArialBold", fontSize=10.6, leading=12.5,
                              spaceBefore=10.56, spaceAfter=2.3, keepWithNext=True),
    "subsection": ParagraphStyle("Subsection", fontName="ArialBold", fontSize=8.6, leading=10.5,
                                 spaceBefore=5.28, spaceAfter=1.2, keepWithNext=True),
    "bullet": ParagraphStyle("Bullet", fontName="Times-Roman", fontSize=10.6, leading=12.48,
                             leftIndent=8.0, firstLineIndent=-8.0, spaceAfter=9.6),
    "code": ParagraphStyle("Code", fontName="CourierNew", fontSize=8.6, leading=10.6,
                           leftIndent=17.3, spaceBefore=2.0, spaceAfter=10.56),
    "index": ParagraphStyle("Index", fontName="CourierNew", fontSize=8.6, leading=10.6,
                            leftIndent=6.0, spaceBefore=0, spaceAfter=2.4),
}


class Manual(BaseDocTemplate):
    def __init__(self, path, title, first_top=TOP):
        super().__init__(str(path) if isinstance(path, Path) else path,
                         pagesize=letter, title=f"{title} Programming Guide",
                         author="OpenSpeedy3D and OpenRRedline contributors", invariant=1)
        def frame(top):
            return Frame(LEFT, BOTTOM, BODY_WIDTH, HEIGHT - top - BOTTOM,
                         leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)

        self.addPageTemplates([
            PageTemplate("contents and body", frames=[frame(first_top)], autoNextPageTemplate="body"),
            PageTemplate("body", frames=[frame(TOP)]),
        ])
        self.sections = []

    def afterFlowable(self, flowable):
        if hasattr(flowable, "section"):
            level, title = flowable.section
            location = "section-" + str(len(self.sections))
            self.canv.bookmarkPage(location)
            self.canv.addOutlineEntry(title, location, level=level)
            self.sections.append((level, title, self.page))


def inline(text):
    text = html.escape(text)
    text = re.sub(r"`([^`]+)`", r'<font name="CourierNew">\1</font>', text)
    text = re.sub(r"\*([^*]+)\*", r"<i>\1</i>", text)
    return text


def heading(level, title):
    row = Paragraph(html.escape(title), STYLES[("chapter", "section", "subsection")[level]])
    row.section = (level, title)
    return row


def chapter_story(path):
    story = []
    prose, code = [], []
    in_code = False

    def flush():
        if prose:
            story.append(Paragraph(inline(" ".join(prose)), STYLES["body"]))
            prose.clear()

    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("```"):
            flush()
            if in_code:
                longest = max((pdfmetrics.stringWidth(s, "CourierNew", 8.6) for s in code), default=0)
                if longest > BODY_WIDTH - 17.3:
                    raise ValueError(f"{path.name}: code line exceeds the guide's text column")
                story.append(Preformatted("\n".join(code), STYLES["code"]))
                code.clear()
            in_code = not in_code
        elif in_code:
            code.append(line)
        elif (match := re.match(r"^(#{1,3}) (.+)$", line)):
            flush()
            level = len(match[1]) - 1
            story.append(heading(level, match[2]))
        elif line.startswith("- "):
            flush()
            story.append(Paragraph("• " + inline(line[2:]), STYLES["bullet"]))
        elif line:
            prose.append(line)
        else:
            flush()
    if in_code:
        raise ValueError(f"{path.name}: unclosed code example")
    flush()
    return story


def api_declarations(sdk_root, headers):
    pattern = re.compile(
        r"(?m)^[\w][\w *]*(?:\s|\*)(?P<name>(?:VL_|V_|v_GetPhysicalPages)\w*)"
        r"\s*\([^;{}]*\);"
    )
    for header in headers:
        source = (sdk_root / header).read_text(encoding="utf-8")
        source = re.sub(r"/\*.*?\*/", "", source, flags=re.DOTALL)
        source = re.sub(r"(?m)^#.*(?:\\\n[^\n]*)*", "", source)
        declarations = {match["name"]: " ".join(match[0].split()) for match in pattern.finditer(source)}
        if not declarations:
            raise ValueError(f"No public declarations found in {header}")
        yield header.rsplit("/", 1)[-1], declarations


def api_index(sdk_root, headers):
    story = [heading(0, "API Declaration Index"),
             Paragraph("Use the declarations below to locate an entry point in the public headers. "
                       "The header remains the definition of its argument types and calling convention.",
                       STYLES["body"])]
    for header, declarations in api_declarations(sdk_root, headers):
        story.append(heading(1, header))
        for name, declaration in sorted(declarations.items()):
            before, after = declaration.split(name, 1)
            line = f'{html.escape(before)}<b>{name}</b>{html.escape(after)}'
            story.append(Paragraph(line, STYLES["index"]))
    return story


def text_at(c, x, top, value, font, size):
    c.setFont(font, size)
    c.drawString(x, HEIGHT - top, value)


def imprint(c, x, top, value, font):
    c.saveState()
    line = c.beginText(x, HEIGHT - top)
    line.setFont(font, 7.7)
    line.setHorizScale(80)
    line.textOut(value)
    c.drawText(line)
    c.restoreState()


def small_caps(c, x, y, label):
    for char in label:
        size = 8.1 if char.islower() else 11.5
        c.setFont("TNR", size)
        c.drawString(x, y, char.upper())
        x += pdfmetrics.stringWidth(char.upper(), "TNR", size)
    return x


def contents(c, items, start, start_y):
    y = start_y
    for index, (level, name, page) in enumerate(items, start=start):
        x = 86.3 + level * 9.6
        if not level:
            name = name.upper()
            c.setFont("TNRBold", 11.5)
            c.drawString(x, y, name)
            end = x + pdfmetrics.stringWidth(name, "TNRBold", 11.5)
        elif level == 1:
            end = small_caps(c, x, y, name)
        else:
            c.setFont("TNRItalic", 11.5)
            c.drawString(x, y, name)
            end = x + pdfmetrics.stringWidth(name, "TNRItalic", 11.5)
        c.setFont("TNR", 11.5)
        c.drawString(end + 10, y, str(page + 1))
        c.linkRect("", "section-" + str(index), (x, y - 2, min(RIGHT, end + 28), y + 10),
                   relative=0, thickness=0)
        y -= contents_step(level)
    return y


def contents_step(level):
    return 13.43 if level else 18.2


COVER_ENTRIES = 17


def front_matter(c, name, subtitle, toc):
    c.setFillColor(colors.black)
    imprint(c, 86.3, 58.2, "OPEN VÉRITÉ", "ArialBold")
    note = ("Independent SDK project", subtitle.split(" and ")[0], "Programming reference")
    for i, line in enumerate(note):
        imprint(c, 86.3, 67.8 + i * 8.6, line, "Arial")
    for i in range(10):
        c.circle(141, HEIGHT - (59 + i * 23.0), 0.82, stroke=0, fill=1)
        if i < 9:
            c.circle(193, HEIGHT - (59 + i * 23.0), 0.82, stroke=0, fill=1)
    text_at(c, LEFT + 1, 153.0, "Vérité", "TNR", 28.8)
    c.setFillGray(0.73)
    for i in range(10):
        c.circle(36.8 + i * 7.2, HEIGHT - 304, 1.5, stroke=0, fill=1)
    c.setFillGray(0)
    text_at(c, LEFT, 302.8, name, "ArialBold", 34.5)
    text_at(c, LEFT, 344.1, "Programming Guide", "ArialBold", 34.5)
    text_at(c, LEFT, 446.1, "Guide to the open SDK for", "TNRItalic", 19.2)
    text_at(c, LEFT, 469.0, "Vérité Graphics Rendering", "TNRItalic", 19.2)
    text_at(c, LEFT, 499.1, name + " Programming Guide", "ArialBold", 13.4)
    contents(c, toc[:COVER_ENTRIES], 0, HEIGHT - 523.8)
    c.showPage()
    last_y = contents(c, toc[COVER_ENTRIES:], COVER_ENTRIES, HEIGHT - 22.0)
    if last_y < 21:
        raise ValueError("The contents need another page")


def build(sdk_root, name, directory):
    import io

    subtitle, headers, chapter_file = CATALOG[name]
    draft = Manual(io.BytesIO(), name)
    sources = ROOT / "tools" / "docs"
    make_story = lambda: chapter_story(sources / chapter_file) + api_index(sdk_root, headers)
    draft.build(make_story())
    first_top = 34.0 + sum(contents_step(level) for level, _, _ in draft.sections[COVER_ENTRIES:])
    draft = Manual(io.BytesIO(), name, first_top=first_top)
    draft.build(make_story())
    target = directory / (name + "-Programming-Guide.pdf")
    final = Manual(target, name, first_top=first_top)

    def make_canvas(filename, **kwargs):
        pdf = canvas.Canvas(filename, **kwargs)
        front_matter(pdf, name, subtitle, draft.sections)
        return pdf

    final.build(make_story(), canvasmaker=make_canvas)
    if final.sections != draft.sections:
        raise ValueError("Pagination changed between measurement and final render")
    print(target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk-root", type=Path, default=ROOT / "sdk")
    parser.add_argument("--font-directory", type=Path, default=Path("C:/Windows/Fonts"))
    parser.add_argument("--output-directory", type=Path, default=ROOT / "reports")
    args = parser.parse_args()
    register_fonts(args.font_directory)
    args.output_directory.mkdir(parents=True, exist_ok=True)
    for name in CATALOG:
        build(args.sdk_root, name, args.output_directory)


if __name__ == "__main__":
    main()

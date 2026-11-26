"""Quest dialog markup of the 627 KR client (specs-20261125/dealer-quest-menu-hang.md).

The client (sub_8F66AE) parses RC_GetQuestList.Nvarchar3 (offer dialog) and Nvarchar5 (reward dialog) with expat and counts the <p> children of the
root element as pages; every page shows the text of its <t>.  Plain text gives 0 pages and the accept button never appears.
    <d><p><t>page 1</t></p><p><t>page 2</t></p></d>
Text rules (sub_8F90A1): literal backslash-n = line break, [ and ] = colour codes, @CharacterName = the character name.  & < > are escaped (expat).

PAGE_MAX is ARBITRARY (no original data; the spec calls 51..70 characters per quest dialog normal): sentences are packed into pages of at most 60 characters.
COLUMN_CHARS = 400 is the width of both columns (the StringBag column the same row class reads is nvarchar(4000), longest value in use 395).
"""
import re

PAGE_MAX = 60
COLUMN_CHARS = 400
FALLBACK_REWARD = "보상을 받으세요."   # ARBITRARY: used when Nvarchar4 is empty


def is_markup(text):
    return text is not None and text.startswith("<d>")


def _escape(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def _pages(text, page_max):
    pages, cur = [], ""
    for sentence in re.split(r"(?<=[.!?])\s+", text.strip()):
        if not sentence:
            continue
        while len(sentence) > page_max:                    # a single long sentence: cut at the last blank before the limit
            cut = sentence.rfind(" ", 0, page_max + 1)
            cut = cut if cut > 0 else page_max
            if cur:
                pages.append(cur)
                cur = ""
            pages.append(sentence[:cut].strip())
            sentence = sentence[cut:].strip()
        if cur and len(cur) + 1 + len(sentence) > page_max:
            pages.append(cur)
            cur = sentence
        else:
            cur = (cur + " " + sentence).strip()
    if cur:
        pages.append(cur)
    return pages


def to_markup(text, page_max=PAGE_MAX):
    """Plain text -> markup (unchanged when it already is markup; '' stays '')."""
    if text is None or text == "" or is_markup(text):
        return text
    out = "<d>" + "".join(f"<p><t>{_escape(p)}</t></p>" for p in _pages(text, page_max)) + "</d>"
    if len(out) > COLUMN_CHARS:
        raise ValueError(f"markup longer than {COLUMN_CHARS} characters: {out!r}")
    return out


def reward_markup(completion_text):
    """Nvarchar5: the markup of Nvarchar4 (completion text), else the markup of FALLBACK_REWARD."""
    return to_markup(completion_text) if completion_text else to_markup(FALLBACK_REWARD)


if __name__ == "__main__":
    for sample in ("한마음마트(역삼1동)의 의뢰입니다.", "의뢰를 완료했습니다. 보상을 받으세요.", "A & B <c>", "가" * 130):
        print(to_markup(sample))

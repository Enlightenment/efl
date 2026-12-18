"""Read the parameters of the public constructor of a generated C# class."""
import re

_CLOSING = {'(': ')', '<': '>', '[': ']'}


def _split_top_level(text, separator):
    """Split text at the separators that are not inside (), <> or []."""
    parts = []
    depth = 0
    start = 0
    for i, c in enumerate(text):
        if c in _CLOSING:
            depth += 1
        elif c in _CLOSING.values():
            depth -= 1
        elif c == separator and depth == 0:
            parts.append(text[start:i])
            start = i + 1
    parts.append(text[start:])
    return parts


def _matching_parenthesis(source, opening):
    depth = 0
    for i in range(opening, len(source)):
        if source[i] == '(':
            depth += 1
        elif source[i] == ')':
            depth -= 1
            if depth == 0:
                return i
    return -1


def constructor_parameters(source, klass):
    """The parameter names, in order and after the parent, of the public
    constructor of klass in the C# source, or None when it has none.

    A program passes them by position, so the order is API. A type may hold
    commas (Dictionary<string, int>) and a default value may too."""
    found = re.search(r'public\s+' + re.escape(klass) + r'\((?=Efl\.Object\??\s+parent)', source)
    if not found:
        return None
    opening = found.end() - 1
    closing = _matching_parenthesis(source, opening)
    if closing < 0:
        return None
    names = []
    for parameter in _split_top_level(source[opening + 1:closing], ',')[1:]:
        declaration = _split_top_level(parameter, '=')[0].split()
        if declaration:
            names.append(declaration[-1])
    return names

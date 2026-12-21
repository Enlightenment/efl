"""Read the parameters of the public constructor of a generated C# class."""
import collections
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


Parameter = collections.namedtuple('Parameter', 'name type optional')


def constructor_signature(source, klass):
    """The parent default and the parameters, after the parent, of the public
    constructor of klass in the C# source, or None when it has none.

    Returns (parent_optional, [Parameter(name, type, optional)]). A program
    passes the parameters by position, so their order and types are API, and a
    default is what lets it leave one out. A type may hold commas
    (Dictionary<string, int>) and a default value may too; the type is
    returned without any whitespace."""
    found = re.search(r'public\s+' + re.escape(klass) + r'\((?=Efl\.Object\??\s+parent)', source)
    if not found:
        return None
    opening = found.end() - 1
    closing = _matching_parenthesis(source, opening)
    if closing < 0:
        return None
    declarations = _split_top_level(source[opening + 1:closing], ',')
    parent_optional = len(_split_top_level(declarations[0], '=')) > 1
    parameters = []
    for declaration in declarations[1:]:
        parts = _split_top_level(declaration, '=')
        words = parts[0].split()
        if words:
            parameters.append(Parameter(words[-1], ''.join(words[:-1]), len(parts) > 1))
    return parent_optional, parameters


def constructor_parameters(source, klass):
    """The parameter names, in order and after the parent, of the public
    constructor of klass in the C# source, or None when it has none."""
    signature = constructor_signature(source, klass)
    if signature is None:
        return None
    return [parameter.name for parameter in signature[1]]

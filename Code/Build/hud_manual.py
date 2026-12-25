# Writes the tables of docs/hud-extended.md from the code of the HUD, so that they say what is there: python Code/Build/hud_manual.py [--check]
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HUD = os.path.join(ROOT, 'Code', 'BF2', 'Menu', 'HudExtended')
PAGE = os.path.join(ROOT, 'docs', 'hud-extended.md')


def source(name):
    return open(os.path.join(HUD, name), encoding='utf-8').read()


def rows(text, begin, end, words):
    """The rows of a table in the code: `words` strings each."""
    part = text[text.index(begin):]
    part = part[:part.index(end)]
    text_ = r'"((?:[^"\\]|\\.)*)"'
    return [tuple(w.replace('\\"', '"').replace('\\\\', '\\') for w in m.groups()) for m in re.finditer(r'\{\s*' + r',\s*'.join([text_] * words), part)]


def cell(text):
    return text.replace('|', '\\|')


def commands():
    out = ['| Line | What it does |', '|---|---|']
    last = None
    names = {'variables': 'Variables, colours, events', 'place': 'Place', 'animation': 'Movement', 'drawing': 'Drawing', 'layers': 'Layers', 'sounds': 'Sounds', 'hits': 'When he is hit', 'look': 'Glass, light and palettes', 'models': 'Models', 'tools': 'Tools'}
    for group, name, of, wants, about in rows(source('HudBook.cpp'), 'const Row kRows[]', '\n};', 5):
        if group != last:
            out.append('| **%s** | |' % names[group])
            last = group
        words = []
        for word in re.findall(r'\[?\S+?:(?:one\([^)]*\)|\w+)\]?', wants):
            left = word.startswith('[')
            what, kind = word.strip('[]').split(':', 1)
            shown = '\\|'.join(kind[4:-1].split(',')) if kind.startswith('one(') else what
            words.append('[%s]' % shown if left else shown)
        out.append('| `%s` | %s |' % (' '.join([name] + words).replace('\\|', '/'), cell(about)))
    return out


def functions():
    return ['| Function | What it is |', '|---|---|'] + ['| `%s(%s)` | %s |' % (n, w, cell(a)) for n, w, a in
            [(m[0], m[1], m[2]) for m in re.findall(r'\{ "(\w+)", "([^"]*)", \d+, \d+, "((?:[^"\\]|\\.)*)" \}', source('HudExpression.cpp'))]]


def events():
    return ['| Event | It comes when |', '|---|---|'] + ['| `%s` | %s |' % (n, cell(a)) for n, a in rows(source('HudEvents.cpp'), 'kGame[]', '\n};', 2)]


def variables():
    text = source('HudValues.cpp')
    kinds = {'bool': 'true or false', 'int': 'whole number', 'float': 'number'}
    out = ['| Variable | Kind | What it is |', '|---|---|---|']
    out += ['| `%s` | %s | %s |' % (n, kinds[k], cell(a)) for k, n, a in re.findall(r'ONE\((\w+), (\w+), "((?:[^"\\]|\\.)*)"\)', text)]
    many = dict(re.findall(r'\bk(Mates|Seats|Weapons|Flags|Contacts|Marks|Visions) = (\d+)', text))
    calls = {'one': 'true or false', 'two': 'whole number', 'three': 'number', 'four': 'words', 'five': 'words'}
    out += ['| `%s` | %s | %s |' % (n, calls[c], cell(w)) for c, n, w in re.findall(r'\n    (one|two|three|four|five)\("(\w+)", &[\w.]+, "((?:[^"\\]|\\.)*)"', text)]
    for block in re.finditer(r'for \(int i = 0; i < k(Mates|Seats|Weapons|Flags|Contacts|Marks|Visions); \+\+i\)\s*\{\s*const std::string name = "(\w+)" \+ std::to_string\(i \+ 1\);(.*?)\n    \}', text, re.S):
        for call, name, about in re.findall(r'(one|two|three|four|five)\(name \+ "(\w+)", &[\w.]+, "([^"]*)"', block[3]):
            about = about.replace(' number ', ' of that number').rstrip() if about.endswith(' number ') else about
            out.append('| `%s1%s` to `%s%s%s` | %s | %s |' % (block[2], name, block[2], many[block[1]], name, calls[call], cell(about)))
    return out


# Events that an example names and that nobody raises: the game would leave its line out.
def strangers():
    known = set(re.findall(r'\{ "(\w+)", "', open(os.path.join(ROOT, 'Code', 'BF2', 'Menu', 'HudExtended', 'HudEvents.cpp'), encoding='utf-8').read()))
    folder, wrong = os.path.join(ROOT, 'ModKit', 'Menu', 'HUD', 'HudSetup', 'OpenBF2'), []
    for path in [PAGE] + [os.path.join(folder, name) for name in sorted(os.listdir(folder))]:
        text = open(path, encoding='utf-8').read()
        own = known | set(re.findall(r'hudBuilder\.createEvent (\w+)', text))
        for name in re.findall(r'^(?:rem )?hudBuilder\.(?:playAnimationOn|setNodeSoundOn) \S+ (\w+)|\bsince\((\w+)\)', text, re.M):
            name = name[0] or name[1]
            if name not in own and name not in ('event',):
                wrong.append('%s: %s' % (os.path.basename(path), name))
    return wrong


def main():
    wrong = strangers()
    if wrong:
        raise SystemExit('there is no such event: ' + ', '.join(wrong))
    page = old = open(PAGE, encoding='utf-8', newline='').read()
    for name, table in (('commands', commands()), ('functions', functions()), ('events', events()), ('variables', variables())):
        assert len(table) > 5, name
        begin = '<!-- table:%s -->' % name
        at = page.index(begin) + len(begin)
        page = page[:at] + '\n' + '\n'.join(table) + '\n' + page[page.index('<!-- end -->', at):]
    if '--check' in sys.argv:
        if page != old:
            raise SystemExit('docs/hud-extended.md is not what the code says: python Code/Build/hud_manual.py')
        print('docs/hud-extended.md is as the code says')
        return
    open(PAGE, 'w', encoding='utf-8', newline='').write(page)
    print('written:', PAGE)


main()

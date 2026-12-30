# make_kit.py <folder> : what a modder gets. The archives that a mod mounts, the files with its lines, and the two manuals as pages for a browser.
# The table of the functions comes out of Code/BF2/Game/Functions/FunctionBook.h, so that it is the one of this version.
import html, os, re, sys, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BOOK = os.path.join(HERE, '..', 'Code', 'BF2', 'Game', 'Functions', 'FunctionBook.h')
GROUPS = {'pages': ('Pages', 'Pages'), 'hud': ('Pendant la partie', 'During the match'), 'spawn': ('Apparition', 'The spawn'), 'combat': ('Combat', 'Combat'), 'kits': ('Kits', 'Kits'),
          'squads': ('Escouades', 'Squads'), 'command': ('Commandant', 'The commander'), 'radar': ('Radars', 'Radars'), 'feel': ('Sensations', 'What is felt'), 'vision': ('Visions', 'Visions'), 'image': ('Image', 'The picture'), 'effects': ('Effets', 'Effects'),
          'audio': ('Son', 'Sound'), 'animation': ('Animations', 'Animations'), 'lamps': ('Lumière', 'Light'), 'smoke': ('Fumée', 'Smoke')}
FRENCH = {
    'pages.menu': 'Notre menu principal, options, chargement, pause et fin de manche, à la place de ceux du mod',
    'pages.options': 'Un bouton dans le menu du mod, qui ouvre nos options',
    'pages.spawn': "Notre écran d'apparition, à la place de celui du mod",
    'pages.squad': "À côté, l'écran de l'escouade : qui en fait partie, dans quel état",
    'pages.arsenal': "À côté, l'arsenal : ce qui se monte sur les armes et ce que cela change",
    'pages.command': "L'écran du commandant, à la place de celui du mod",
    'pages.career': 'La carrière du joueur : grades, armes qui se débloquent, insignes et médailles',
    'pages.arrange': 'Le joueur dispose les pages à son goût : place, taille, blocs masqués',
    'hud.squadList': "L'escouade au bord de l'écran, les blessés en premier",
    'hud.downScreen': 'À terre : le temps qui reste à un infirmier, et comment abandonner',
    'audio.mix': "Notre mixage du son : obstacles, ambiances et volume des messages radio, sur un serveur compatible",
    'animation.bodyStride': "Les jambes vues par le joueur suivent les clips et les vitesses du mod ; sans effet tant que le moteur est livré sans le corps à la première personne",
    'hud.sharpIcons': 'Les petites icônes de la carte ont des bords nets sur tous les écrans, sans toucher aux fichiers',
    'hud.mapShells': "Sur la carte du HUD, chaque obus de son camp à sa place, avec un cercle là où il tombe, et aucun de ceux de l'ennemi",
    'hud.healthLoss': 'Sur la barre de vie, ce qui vient de partir',
    'hud.turnToContact': "Une touche tourne l'arme du poste vers le contact du radar que l'on regarde, à sa vitesse et sans tirer",
    'hud.orderWheel': "La roue des ordres d'un chef et d'un commandant, à la place de la rose du mod",
    'hud.radioList': 'Les demandes en attente en liste, avec une touche pour oui et une pour non',
    'hud.orderLine': "Un ordre écrit : deux lettres d'une escouade et d'un lieu suffisent",
    'spawn.placeView': "Derrière l'écran d'apparition, le lieu où l'on va arriver",
    'spawn.flyIn': "De là jusque dans le soldat, à l'arrivée",
    'spawn.weaponView': "Sur cet écran, l'arme choisie en trois dimensions",
    'combat.damageNumbers': 'Les dégâts infligés, au-dessus de la cible ; jamais sans `sv.hitIndicator`',
    'combat.killerPanel': "Un mort lit qui l'a tué, avec quoi, de quelle distance et la vie qui lui reste : c'est une information sur l'ennemi",
    'combat.killerView': "Secondes pendant lesquelles un mort peut regarder qui l'a tué ; -1 : jusqu'à son retour",
    'combat.hurts': 'Un joueur touché sait comment : balle, souffle, tête. Pour `hudBuilder.setHitEffect`',
    'radar.system': "`Advanced` : les lignes `ObjectTemplate.Ability.radar...` du mod comptent, comme sans cette ligne ; `Legacy` : aucune, et tous les radars sont ceux du jeu d'origine, avec leur `radarRadius`",
    'combat.missiles': "Dans un véhicule qu'un missile suit, on sait où est le missile : pour les variables `Missile...` d'un HUD",
    'kits.mixing': "Ce qui s'échange dans un kit sans fichier dans `Menu/KitBuilder` : 1 même classe des deux armées, 2 même armée, 3 les deux armées",
    'kits.accessories': "Viseurs, silencieux et camouflages de `Menu/Accessories` ; un fichier là-bas suffit",
    'kits.bots': 'Les bots choisissent parmi les armes permises dans leur kit',
    'kits.unlocks': 'Armes à débloquer : 0 à qui les a gagnées, 1 à tout le monde, 2 selon la carrière',
    'kits.waitAfterDown': "L'attente avant de revenir part de la mort, et non de la chute",
    'kits.staysOn': "Un soldat à terre garde son kit et sa tenue à l'image, tant que personne ne l'a ramassé",
    'squads.nameAgain': 'Un chef peut nommer le suivant, pas plus souvent que toutes les tant de secondes',
    'squads.idleLeader': "L'escouade peut remplacer un chef qui n'a rien fait pendant tant de secondes",
    'squads.spawnAfter': "Personne n'apparaît sur un chef nommé depuis moins de tant de secondes",
    'squads.cameras': "La caméra d'un coéquipier, pour qui attend de revenir et pour un chef ; 2 : pour toute l'escouade, même en vie",
    'squads.records': 'Un chef lit ce que chacun a fait dans la manche, un commandant tout son camp',
    'squads.marks': "Un membre montre quelque chose avec une touche ; son escouade, bots compris, le sait pendant tant de secondes",
    'feel.shake': "La vue tremble selon les composants d'une arme, d'un projectile ou d'un véhicule, et de celui qui le ressent : `CameraShakeComp`, `VehicleShakeComp`, `CameraResponseComp`",
    'feel.stun': "Une bombe sonne qui est tout près, bots compris, et qui est à terre a un son à lui : `ExplosionStunComp`, `DownStateComp`",
    'feel.hits': "Un coup reçu pousse la vue et l'arme d'un soldat, selon d'où il vient et ce qu'il a coûté : `HitReactionComp`",
    'feel.suppression': "Les balles qui passent près rétrécissent la vue d'un ennemi, et les bots baissent la tête selon les mêmes nombres : `ProjectileSuppressionComp`, `SuppressionMeterComp`",
    'feel.death': "Qui tombe le voit par ses propres yeux, regarde autour de lui à terre, et sort de son corps quand il meurt : `DeathCameraComp`",
    'lamps.many': "Avec DirectX 12, chaque lampe, éclair ou incendie éclaire ce qui l'entoure, autant qu'il y en a, et les murs arrêtent la lumière",
    'lamps.shots': "Avec lamps.many, mètres qu'un tir éclaire quand la flamme de son arme (un effet dont le nom contient muzz, sans silenced) n'a pas de lampe ; 0 : aucun",
    'lamps.fires': "Avec lamps.many, mètres qu'un feu qui dure éclaire (un effet dont le nom contient fire, flame ou burning) quand il n'a pas de lampe ; 0 : aucun",
    'lamps.bounce': "Avec DirectX 12, les murs et le sol renvoient la lumière reçue, avec leur couleur ; une maison sans lightmap s'assombrit à l'intérieur",
    'vision.darkness': "Une carte de nuit : un bot sans appareil ne voit pas plus loin, sauf qui a une lampe allumée ; dans le `Init.con` de la carte",
    'vision.bodies': "La chaleur d'un soldat pour qui voit en thermique (`ObjectTemplate.vision.add thermal`), si son modèle ne dit rien",
    'vision.vehicles': "Celle d'un véhicule qui a roulé, et d'une épave",
    'command.plans': "Avec Maj, un ordre du commandant attend que l'escouade ait fini le précédent",
    'command.sky': "Sa carte devient la vue du terrain lui-même, d'en haut",
    'command.cameras': "Il regarde par les yeux d'un soldat : 1 tant que son antenne tient, 2 toujours",
    'command.range': "Mètres jusqu'où il commande autour de ses installations ; 0 : partout",
    'command.linkRange': 'Mètres au-delà desquels sa radio se tait ; 0 : deux fois et demie la distance ci-dessus',
    'command.postsNeedFlag': "Une installation près d'un drapeau perdu ne sert plus à personne",
    'image.presets': "Ce qu'OpenBF2 ajoute à l'image se règle selon l'ordinateur, tant que le joueur n'a rien choisi",
    'image.grass': 'L\'herbe des cartes pousse au hasard et non en rangées',
    'effects.lines': "Les lignes `ObjectTemplate.fx...` des effets comptent, et un effet peut en remplacer un autre partout : `openbf2.effects.replace`",
    'effects.hide': "La poussière d'une explosion cache aux bots celui qui est derrière, et son nom aux joueurs, autant que ses particules ; `ObjectTemplate.fx.hides` d'un effet le dit autrement",
    'smoke.volume': "La fumée d'un projectile (`ObjectTemplate.smoke...`) remplit la pièce où elle est, s'arrête aux murs et cache autant à tout le monde, bots compris",
}


def functions():
    text = open(BOOK, encoding='utf-8').read()
    found = re.findall(r'ONE\(\w+, "([^"]+)", (-?\d+), (\d+), (?:true|false), "([^"]*)"\)', text)
    names = [one[0] for one in found]
    assert found and set(names) == set(FRENCH), 'the French table lacks or has too many: %s' % sorted(set(names) ^ set(FRENCH))
    return found


def table(french):
    out, last = [], ''
    for name, least, most, about in functions():
        group = name.split('.')[0]
        if group != last:
            out += ['', '### ' + GROUPS[group][0 if french else 1], '', '| Ligne | De, à | Effet |' if french else '| Line | From, to | What it does |', '|---|---|---|']
            last = group
        told = FRENCH[name] if french else about[0].upper() + about[1:]
        out.append('| `openbf2.%s` | %s, %s | %s |' % (name, least, most, told))
    return '\n'.join(out).strip()


# Headings, paragraphs, lists, tables and code: as much of Markdown as the manuals use.
def page(text, title):
    def inline(line):
        codes = []                          # put aside first: bold words can have a name of a file in them, and a name can have asterisks
        def aside(found):
            codes.append('<code>' + html.escape(found.group(1)) + '</code>')
            return '\0%d\0' % (len(codes) - 1)
        line = html.escape(re.sub(r'`([^`]+)`', aside, line), quote=False)
        return re.sub('\0(\\d+)\0', lambda found: codes[int(found.group(1))], re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', line))
    out, lines, i = [], text.split('\n'), 0
    while i < len(lines):
        line = lines[i]
        if line.startswith('```'):
            end = lines.index('```', i + 1)
            out.append('<pre>' + html.escape('\n'.join(lines[i + 1:end])) + '</pre>')
            i = end
        elif line.startswith('#'):
            level = len(line) - len(line.lstrip('#'))
            out.append('<h%d>%s</h%d>' % (level, inline(line[level:].strip()), level))
        elif line.startswith('|'):
            rows = []
            while i < len(lines) and lines[i].startswith('|'):
                rows.append([cell.strip() for cell in lines[i].strip('|').split('|')])
                i += 1
            i -= 1
            out.append('<div class="wide"><table><tr>' + ''.join('<th>%s</th>' % inline(cell) for cell in rows[0]) + '</tr>'
                       + ''.join('<tr>' + ''.join('<td>%s</td>' % inline(cell) for cell in row) + '</tr>' for row in rows[2:]) + '</table></div>')
        elif re.match(r'(\d+\.|-) ', line):
            kind = 'ol' if line[0].isdigit() else 'ul'
            items = []
            while i < len(lines) and (re.match(r'(\d+\.|-) ', lines[i]) or lines[i].startswith('   ')):
                if lines[i].startswith('   '):
                    items[-1] += '<br>' + inline(lines[i].strip())
                else:
                    items.append(inline(re.sub(r'^(\d+\.|-) ', '', lines[i])))
                i += 1
            i -= 1
            out.append('<%s>' % kind + ''.join('<li>%s</li>' % item for item in items) + '</%s>' % kind)
        elif line.strip():
            out.append('<p>' + inline(line) + '</p>')
        i += 1
    style = ('body{font:16px/1.55 "Segoe UI",sans-serif;color:#dfe5ec;background:#12161c;max-width:980px;margin:0 auto;padding:32px 20px 80px}h1{font-size:28px}h2{margin-top:40px;font-size:22px;color:#fff}'
             'h3{margin-top:26px;font-size:17px;color:#8fc1ff}code{font:14px Consolas,monospace;background:#1e2631;padding:1px 5px;border-radius:4px;color:#ffd48a}pre{font:14px/1.5 Consolas,monospace;background:#1a212b;'
             'padding:14px 16px;border-radius:8px;overflow:auto}table{border-collapse:collapse;width:100%}th,td{text-align:left;vertical-align:top;padding:7px 10px;border-bottom:1px solid #28313d}th{color:#9aa7b5;'
             'font-weight:600}.wide{overflow-x:auto}li{margin:7px 0}')
    return ('<!DOCTYPE html>\n<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>%s</title><style>%s</style></head><body>\n%s\n</body></html>\n'
            % (html.escape(title), style, '\n'.join(out)))


def crlf(data):
    return data.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


def archive(folder):
    import io
    data = io.BytesIO()
    root = os.path.join(HERE, folder)
    with zipfile.ZipFile(data, 'w', zipfile.ZIP_DEFLATED) as into:
        for base, _, names in sorted(os.walk(root)):
            for name in sorted(names):
                path = os.path.join(base, name)
                one = zipfile.ZipInfo(os.path.relpath(path, root).replace('\\', '/'), (2026, 1, 1, 0, 0, 0))
                one.compress_type = zipfile.ZIP_DEFLATED
                into.writestr(one, crlf(open(path, 'rb').read()))
    return data.getvalue()


def files():
    made = {'OpenBF2/Objects_server.zip': archive('Objects'), 'OpenBF2/Menu_server.zip': archive('Menu')}
    for name in ('OpenBF2/openbf2.con', 'OpenBF2/GameLogic.con', 'OpenBF2/Bots.ai', 'OpenBF2/Sound.con'):
        made[name] = crlf(open(os.path.join(HERE, name), 'rb').read())
    said = made['OpenBF2/openbf2.con'].decode('utf-8')
    for name, _, _, _ in functions():
        assert re.search(r'^openbf2\.%s ' % re.escape(name), said, re.M), 'openbf2.con has no line for ' + name
    for manual, mark, french in (('MANUEL', '@FONCTIONS@', True), ('MANUAL', '@FUNCTIONS@', False)):
        text = open(os.path.join(HERE, manual + '.md'), encoding='utf-8').read()
        assert text.count(mark) == 1
        made[manual + '.html'] = crlf(page(text.replace(mark, table(french)), text.split('\n')[0].lstrip('# ')).encode('utf-8'))
    return made


if __name__ == '__main__':
    into = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'out', 'ModKit')
    for name, data in files().items():
        path = os.path.join(into, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as file:
            file.write(data)
        print('%7d  %s' % (len(data), name))

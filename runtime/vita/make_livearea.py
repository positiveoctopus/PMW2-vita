"""
Génère les images LiveArea du paquet Vita (sce_sys/) : icône 128x128, fond 840x500,
image de démarrage 280x158 et template.xml, en PNG à palette 8 bits comme l'attend la Vita.

- Icône : celle de PES5.exe (48 x 48, agrandie), lue dans l'exe de chacun au moment de la
  construction ; elle n'est donc jamais dans le dépôt. Sans exe lisible : une icône en texte.
- Fond : l'image facultative donnée en second argument (game/livearea_fond.png, par exemple
  une capture de l'écran titre prise sur la Vita avec PS + Start), sans ses bandes noires,
  agrandie à 840 de large et recadrée en gardant le haut. Sans elle : un fond sombre et jaune,
  dans le style de l'icône, avec le titre en bas, hors du bouton Démarrer.
- Image de démarrage : avec une image de fond, la partie du fond que recouvre le bouton
  Démarrer (le bouton fait alors fenêtre sur le fond) ; sinon, l'icône du jeu.

Usage : python -I runtime/vita/make_livearea.py <sce_sys> [PES5.exe] [image de fond]
"""
import io
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

# Place de l'image de démarrage dans le fond (style « a1 »), mesurée sur une capture du
# LiveArea : 280 x 158 à partir de (280, 139) ; le cadre du bouton la déborde de 5 pixels.
PORTE = (280, 139, 560, 297)
JAUNE = (250, 200, 30)


def police(taille):
    for nom in ("arialbd.ttf", "arial.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(nom, taille)
        except OSError:
            pass
    return ImageFont.load_default()


def enregistrer(im, chemin, photo=False):
    """PNG à palette de 256 couleurs ; tramage pour les images photographiques."""
    tramage = Image.Dither.FLOYDSTEINBERG if photo else Image.Dither.NONE
    im.convert("RGB").quantize(256, method=Image.Quantize.MEDIANCUT, dither=tramage).save(chemin, optimize=True)


def icone_exe(exe):
    """L'icône 48 x 48 de l'exe (ressource RT_ICON), ou None."""
    try:
        import pefile
        pe = pefile.PE(exe, fast_load=True)
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        meilleure = None
        for t in pe.DIRECTORY_ENTRY_RESOURCE.entries:
            if t.id != pefile.RESOURCE_TYPE["RT_ICON"]:
                continue
            for e in t.directory.entries:
                d = e.directory.entries[0].data.struct
                brut = pe.get_data(d.OffsetToData, d.Size)
                if brut[:4] == b"\x89PNG":
                    im = Image.open(io.BytesIO(brut))
                else:
                    # image DIB d'icône : on lui remet un en-tête de fichier .ico
                    w = struct.unpack("<I", brut[4:8])[0]
                    bpp = struct.unpack("<H", brut[14:16])[0]
                    tete = struct.pack("<HHH", 0, 1, 1) + struct.pack(
                        "<BBBBHHII", w % 256, w % 256, 0, 0, 1, bpp, len(brut), 22)
                    im = Image.open(io.BytesIO(tete + brut))
                im = im.convert("RGBA")
                if meilleure is None or im.width > meilleure.width:
                    meilleure = im
        return meilleure
    except Exception as err:                                    # exe absent ou illisible
        print("LiveArea : icône de l'exe non lue (%s)" % err)
        return None


def degrade(w, h):
    """Fond sombre de l'icône du jeu : gris anthracite vers noir, de haut en bas."""
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):
        v = int(58 - 46 * y / max(h - 1, 1))
        d.line([(0, y), (w, y)], fill=(v, v, v + 2))
    return im


def texte_centre(d, w, y, texte, taille, couleur):
    f = police(taille)
    d.text(((w - d.textlength(texte, font=f)) / 2, y), texte, font=f, fill=couleur)


def carte_texte(w, h, lignes):
    """Repli sans icône : le titre en texte, sur le fond sombre."""
    im = degrade(w, h)
    d = ImageDraw.Draw(im)
    total = sum(s for _, s in lignes) + 8 * (len(lignes) - 1)
    y = (h - total) // 2
    for i, (texte, taille) in enumerate(lignes):
        texte_centre(d, w, y, texte, taille, JAUNE if i == 0 else (235, 235, 235))
        y += taille + 8
    return im


def fond_image(chemin):
    """L'image de fond donnée, sans bandes noires, agrandie à 840 de large, recadrée à 500."""
    im = Image.open(chemin).convert("RGB")
    cadre = im.convert("L").point(lambda v: 255 if v > 12 else 0).getbbox()
    if cadre:
        im = im.crop(cadre)
    h = round(im.height * 840 / im.width)
    if h < 500:                                                 # image trop large : on remplit en hauteur
        w = round(im.width * 500 / im.height)
        im = im.resize((w, 500), Image.LANCZOS)
        x = (w - 840) // 2
        return im.crop((x, 0, x + 840, 500))
    im = im.resize((840, h), Image.LANCZOS)
    # On garde surtout le haut : sur l'écran titre de PES 5, le « 5 » tombe alors sous le bouton
    # Démarrer et la ligne « appuyer sur une touche » sort du cadre.
    y = round((h - 500) * 0.23)
    return im.crop((0, y, 840, y + 500))


def fond_style():
    """Fond sans image : dégradé sombre, filet jaune et titre sous le bouton Démarrer."""
    im = degrade(840, 500)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 330, 840, 333], fill=JAUNE)
    texte_centre(d, 840, 352, "Pro Evolution Soccer 5", 56, (240, 240, 240))
    texte_centre(d, 840, 428, "portage PS Vita", 30, JAUNE)
    return im


def main():
    sortie = sys.argv[1]
    exe = sys.argv[2] if len(sys.argv) > 2 else None
    image = sys.argv[3] if len(sys.argv) > 3 and os.path.isfile(sys.argv[3]) else None
    contenu = os.path.join(sortie, "livearea", "contents")
    os.makedirs(contenu, exist_ok=True)

    icone = icone_exe(exe) if exe else None
    if icone is not None:
        petite = degrade(128, 128)
        grande = icone.resize((128, 128), Image.LANCZOS)
        petite.paste(grande, (0, 0), grande)
    else:
        petite = carte_texte(128, 128, [("PES 5", 36), ("portage", 18)])
    enregistrer(petite, os.path.join(sortie, "icon0.png"))

    if image:
        fond = fond_image(image)
        demarrage = fond.crop(PORTE)
        photo = True
    else:
        fond = fond_style()
        if icone is not None:
            demarrage = degrade(280, 158)
            g = icone.resize((136, 136), Image.LANCZOS)
            demarrage.paste(g, ((280 - 136) // 2, (158 - 136) // 2), g)
        else:
            demarrage = carte_texte(280, 158, [("PES 5", 48), ("portage", 22)])
        photo = False
    enregistrer(fond, os.path.join(contenu, "bg.png"), photo)
    enregistrer(demarrage, os.path.join(contenu, "startup.png"), photo)

    with open(os.path.join(contenu, "template.xml"), "w", encoding="utf-8") as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n'
                '<livearea style="a1" format-ver="01.00" content-rev="2">\n'
                '  <livearea-background>\n    <image>bg.png</image>\n  </livearea-background>\n'
                '  <gate>\n    <startup-image>startup.png</startup-image>\n  </gate>\n'
                '</livearea>\n')
    print("LiveArea -> %s (icône : %s ; fond : %s)" % (
        sortie, "celle de l'exe" if icone is not None else "texte", image or "dessiné"))


if __name__ == "__main__":
    main()

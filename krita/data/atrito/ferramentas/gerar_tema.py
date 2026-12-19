#!/usr/bin/env python3
"""Gera os temas Atrito para o Krita a partir das mesmas cores do Atrito Studio.

As cores vêm de stuff/config/qss/Medium/less/themes/AtritoClaro.less (Cinza) e
AtritoNegativo.less (Grafite), no repositório atrito-studio. Para mudar uma cor,
mude aqui e rode de novo:

    python3 krita/data/atrito/ferramentas/gerar_tema.py

Saída:
    krita/data/themes/AtritoCinza.colors e AtritoGrafite.colors (cores do Krita)
    krita/data/atrito/qss/cinza.qss e grafite.qss             (relevos e bordas)
"""
from pathlib import Path
from string import Template

RAIZ = Path(__file__).resolve().parent.parent  # krita/data/atrito
TEMAS_DIR = RAIZ.parent / "themes"

AMARELO = "#EDFF00"  # amarelo da marca: só em detalhes, sempre sobre preto

TEMAS = {
    "Cinza": dict(
        paper="#cfcfcf", ink="#111111", hover="#e2e2e2", off="#767676",
        light="#f7f7f7", shade="#878787", well="#ffffff", active="#1a1a1a",
        line="#b5b5b5", note="#4a4a4a", outline="#111111", stage="#a6a6a6",
        # botão de ferramenta ligado: afundado e claro, porque os ícones do
        # Krita ficam pretos neste tema e sumiriam sobre o preto
        pressed="#b5b5b5",
        # seleção em listas e camadas: o Krita escreve o nome da camada com a
        # cor do texto comum, então aqui ela é cinza médio com texto preto
        sel_bg="#8f8f8f", sel_fg="#000000",
        seta="preta",
        mesa="cinza",
        slider="#1a1a1a",  # preenchimento das réguas de opacidade e tamanho
        negative="#b00000", neutral="#8a6a00", positive="#006e1a",
    ),
    "Grafite": dict(
        paper="#353535", ink="#f2f2f2", hover="#454545", off="#808080",
        light="#5f5f5f", shade="#181818", well="#1f1f1f", active="#0a0a0a",
        line="#4a4a4a", note="#bdbdbd", outline="#0d0d0d", stage="#262626",
        pressed="#0a0a0a",
        sel_bg="#6a6a6a", sel_fg="#ffffff",
        seta="clara",
        mesa="grafite",
        slider="#6a6a6a",
        negative="#ff6a5a", neutral=AMARELO, positive="#7fd36a",
    ),
}


def rgb(h):
    h = h.lstrip("#")
    return ",".join(str(int(h[i:i + 2], 16)) for i in (0, 2, 4))


def grupo(bg, bg_alt, fg, c):
    """Um grupo de cores do formato .colors do KDE."""
    return (
        f"BackgroundAlternate={rgb(bg_alt)}\n"
        f"BackgroundNormal={rgb(bg)}\n"
        f"DecorationFocus={rgb(c['ink'])}\n"
        f"DecorationHover={rgb(c['ink'])}\n"
        f"ForegroundActive={rgb(fg)}\n"
        f"ForegroundInactive={rgb(c['off'])}\n"
        f"ForegroundLink={rgb(fg)}\n"
        f"ForegroundNegative={rgb(c['negative'])}\n"
        f"ForegroundNeutral={rgb(c['neutral'])}\n"
        f"ForegroundNormal={rgb(fg)}\n"
        f"ForegroundPositive={rgb(c['positive'])}\n"
        f"ForegroundVisited={rgb(c['note'])}\n"
    )


def colors(nome, c):
    branco = "#ffffff"
    preto = "#000000"
    s = f"""[ColorEffects:Disabled]
Color={rgb(c['paper'])}
ColorAmount=0
ColorEffect=0
ContrastAmount=0.55
ContrastEffect=1
IntensityAmount=0
IntensityEffect=0

[ColorEffects:Inactive]
ChangeSelectionColor=false
Enable=false

[Colors:Button]
{grupo(c['paper'], c['hover'], c['ink'], c)}
[Colors:Complementary]
{grupo(c['paper'], c['hover'], c['ink'], c)}
[Colors:Selection]
{grupo(c['sel_bg'], c['sel_bg'], c['sel_fg'], dict(c, ink=c['sel_fg'], off='#9a9a9a', note=c['sel_fg']))}
[Colors:Tooltip]
{grupo(preto, preto, branco, dict(c, ink=branco))}
[Colors:View]
{grupo(c['well'], c['well'], c['ink'], c)}
[Colors:Window]
{grupo(c['paper'], c['hover'], c['ink'], c)}
[General]
ColorScheme=Atrito {nome}
Name=Atrito {nome}
shadeSortColumn=false

[KDE]
contrast=4

[WM]
activeBackground={rgb(c['paper'])}
activeBlend={rgb(c['ink'])}
activeForeground={rgb(c['ink'])}
inactiveBackground={rgb(c['paper'])}
inactiveBlend={rgb(c['off'])}
inactiveForeground={rgb(c['off'])}
"""
    return s


def main():
    modelo = Template((RAIZ / "ferramentas" / "modelo.qss").read_text(encoding="utf-8"))
    for nome, c in TEMAS.items():
        (TEMAS_DIR / f"Atrito{nome}.colors").write_text(
            colors(nome, c), encoding="utf-8")
        qss = modelo.substitute(c, yellow=AMARELO)
        (RAIZ / "qss" / f"{nome.lower()}.qss").write_text(
            qss, encoding="utf-8")
        print("gerado:", nome)


if __name__ == "__main__":
    main()

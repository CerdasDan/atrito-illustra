# CLAUDE.md - Regras do Atrito Illustra

Este repositório é o fork do Krita mantido pelo Atrito, para o Atrito Illustra:
o app de ilustração e quadrinhos do Atrito Suite. A animação fica com o Atrito Studio.
Estas regras valem para assistentes de IA que trabalham aqui.

## Base
- A base é a linha estável do Krita 6 (`krita/6.0` em https://invent.kde.org/graphics/krita),
  não a `master` do Krita, que é a versão em desenvolvimento.
- Remoto `upstream`: https://github.com/KDE/krita (espelho; o repositório oficial é o da KDE).

## Como trabalhar
- Toda mudança de código vai em uma branch separada (`v0.1-identidade`, `v0.2-...`),
  nunca direto na `master`. Só entra na `master` depois que o dono do fork testar e aprovar.
- Uma função por vez, em mudanças pequenas e isoladas, para continuar recebendo
  as atualizações do Krita. O que for novo vai em arquivos e pastas próprios (prefixo `atrito`).
- Esconder em vez de arrancar: o que o Illustra não usa (como a animação) sai da interface,
  mas o núcleo do Krita fica como está.
- Toda mudança feita no código do Krita leva um comentário curto começando com `Atrito Illustra:`.

## O que não fazer
- Não mexer no formato do arquivo `.kra`.
- Não remover créditos, avisos de copyright nem licenças originais (GPL v3).
- Não enviar pull requests, issues ou código deste fork para o Krita.
- Não colocar no repositório roteiros, artes, senhas ou chaves (ele é público).
- Entre as IAs, só o Claude trabalha neste repositório.

## Marca
- Logo principal e símbolo do Atrito: podem ser negativados, nunca alterados.
  Eles pertencem ao Atrito e não fazem parte da licença GPL do código.
- Fontes: Boldonse (títulos) e Aleo Regular (textos), licença SIL OFL 1.1.
- Visual: o mesmo do Atrito Studio (paint japonês dos anos 90, temas Cinza e Grafite,
  amarelo #EDFF00 só em pequenos detalhes, sempre sobre preto).

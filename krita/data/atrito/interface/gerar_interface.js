const fs = require('fs'), P = '/home/claude/prototipo/', D = '/home/claude/atrito-illustra/krita/data/atrito/interface/';
const src = fs.readFileSync(P + 'dados.js', 'utf8') + '\n' + fs.readFileSync(P + 'icones.js', 'utf8') + '\n;return {FERRAMENTAS,ABAS,TAMANHOS,MODELOS,PALETA,CINZAS,ICONES};';
const d = new Function(src)();
const B = 'KritaShape/KisToolBrush', pre = { // tipo -> pincel do motor
  'caneta/gpen': 'd)_Ink-3_Gpen', 'caneta/mapa': 'b)_Basic-5_Size_default', 'caneta/tecnica': 'd)_Ink-2_Fineliner', 'caneta/nanquimseco': 'd)_Ink-8_Sumi-e', 'caneta/marcador': 'd)_Ink-2_Fineliner',
  'lapis/hb': 'c)_Pencil-4_Soft', 'lapis/b6': 'c)_Pencil-3_Large_4B', 'lapis/azul': 'c)_Pencil-4_Soft', 'lapis/carvao': 'h)_Charcoal_pencil_large', 'lapis/giz': 'h)_Chalk_Grainy',
  'pincel/redondo': 'b)_Basic-4_Flow_Opacity', 'pincel/chapado': 'b)_Basic-2_Opacity', 'pincel/nanquim': 'd)_Ink-7_Brush_Rough', 'pincel/cerdas': 'f)_Bristles-1_Details',
  'oleo/oleochato': 'i)_Wet_Bristles_Rough', 'oleo/oleoredondo': 'i)_Wet_Paint_Details', 'oleo/cerdas2': 'i)_Wet_Bristles', 'oleo/espatula': 'i)_Wet_Knife',
  'aquarela/aguada': 'j)_Waterpaint_Hard_Edges', 'aquarela/aqdetalhe': 'j)_WaterC_Basic_Round-Fringe_02', 'aquarela/mancha': 'j)_WaterC_Basic_Round-Grain',
  'aerografo/suave': 'b)_Airbrush_Soft', 'aerografo/spray': 'y)_Texture_Spray', 'aerografo/luz': 'l)_Adjust_Dodge',
  'borracha/bdura': 'a)_Eraser_Circle', 'borracha/bmacia': 'a)_Eraser_Soft', 'borracha/bseca': 'h)_Chalk_Soft',
  'misturar/dedo': 'k)_Blender_Smear', 'misturar/suavizar': 'k)_Blender_Blur' };
const A = 'Atrito/Ferramenta', tool = { 'balde/cercar': 'KisToolEncloseAndFill', 'contagotas/*': 'KritaSelected/KisToolColorSampler', 'objeto/camada': 'KritaTransform/KisToolMove', 'objeto/transf': 'KisToolTransform',
  'selecao/ret': 'KisToolSelectRectangular', 'selecao/elipse': 'KisToolSelectElliptical', 'selecao/laco': 'KisToolSelectOutline', 'selecao/varinha': 'KisToolSelectContiguous', 'mao/mover': 'PanTool' };
const ferramentas = Object.entries(d.FERRAMENTAS).map(([id, f]) => ({ id, nome: f.nome, tecla: f.tecla, sobre: f.sobre, tipos: f.subs.map(s => { const k = id + '/' + s.id, o = { id: s.id, nome: s.nome };
  if (s.sobre) o.sobre = s.sobre; if (pre[k]) { o.pincel = pre[k] + '.kpp'; o.motor = B; } else o.motor = tool[k] || tool[id + '/*'] || A; if (s.apaga) o.apaga = true; if (s.cor) o.cor = s.cor;
  const opac = { 'aquarela/aguada': 85, 'aquarela/aqdetalhe': 90, 'aquarela/mancha': 80, 'aerografo/suave': 70, 'aerografo/luz': 60, 'misturar/suavizar': 80 };
  const curto = { mist: 'Mistura com o fundo' };
  // o que o motor ainda não sabe fazer não aparece na tela
  o.ajustes = (s.props || []).filter(p => !['ponta', 'dur', 'quadro'].includes(p.k)).map(p => { const { v, ...r } = p; if (curto[p.k]) r.nome = curto[p.k]; const w = p.k === 'op' && opac[k] ? opac[k] : v; return w === undefined ? r : { ...r, v: w }; }); if (s.mist !== undefined) o.mistura = true; return o; }) }));
const tipo = (f, t) => ferramentas.find(x => x.id === f).tipos.find(x => x.id === t);
tipo('reticula', 'grad').sobre = 'Arraste dentro do quadro: começa escuro e vai clareando para onde você puxar. Só clicar faz de cima para baixo.';
tipo('reticula', 'grad').ajustes.splice(1, 0, { k: 'inv', nome: 'Inverter: do claro para o escuro', tipo: 'liga', v: false });
tipo('requadro', 'modelos').sobre = 'Depois de escolher, puxe a calha ou os cantos para ajustar com a mão.';
const abas = Object.entries(d.ABAS).map(([id, a]) => ({ id, nome: a.nome, icone: a.icone, sobre: a.sobre, inicial: a.ini, grupos: a.grupos.map(([nome, itens]) => ({ nome, itens })) }));
const tamanhos = Object.fromEntries(Object.entries(d.TAMANHOS).map(([k, l]) => [k, l.map(([nome, w, h, un]) => ({ nome, w, h, un }))]));
const mist = [['normal', 'Normal'], ['multiply', 'Multiplicar'], ['screen', 'Clarear'], ['overlay', 'Sobrepor'], ['darken', 'Mais escuro'], ['lighten', 'Mais claro'], ['dodge', 'Luz forte'], ['soft_light', 'Luz suave'], ['color', 'Cor'], ['add', 'Somar']].map(([id, nome]) => ({ id, nome }));
const busca = { requadro: 'painel panel frame border quadro divisao', balao: 'fala speech bubble', reticula: 'tom tone screentone textura meio-tom', linhas: 'foco velocidade speed focus action lines efeito', objeto: 'mover selecionar objeto transformar', balde: 'preencher encher fill pote de tinta', misturar: 'esfumar borrar blend smudge dedo', regua: 'perspectiva simetria ponto de fuga ruler assistente', contagotas: 'cor eyedropper', aerografo: 'spray airbrush', degrade: 'gradiente gradient', mao: 'zoom girar navegar', selecao: 'laco varinha lasso' };
fs.writeFileSync(D + 'interface.json', JSON.stringify({ ferramentas, abas, tamanhos, modelos: d.MODELOS.map(m => m.map(([altura, larguras]) => ({ altura, larguras }))), misturas: mist, paleta: d.PALETA, cinzas: d.CINZAS, busca, icones: d.ICONES }, null, 1));
console.log(ferramentas.length, Object.keys(d.ICONES).join(' '));

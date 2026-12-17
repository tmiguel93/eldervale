# Pipeline de arte realista (MakeHuman CC0 + Blender/bpy)

Gera personagens humanos realistas, riggados e animados em GLB (LOD0 + LOD1), por script, a partir de `data/art/characters/<id>.json`.
Estado: **funcional e validado** para 3 personagens (Guerreiro, Mago, Patrulheiro). Qualidade: **prototipo avancado, nao arte final** (ver "Limites"). v2 (2026-12-17, DEC-0044 PROPOSTA): pecas Quaternius CC0 + cabeca/maos MakeHuman; v1 (DEC-0043): tudo procedural.

## Resultado entregue (medido, 2026-12-17, via `tools/art/check_all.sh` / cgltf v1.15)
Pipeline v2 (DEC-0044, PROPOSTA): pecas Quaternius CC0 (roupas/armadura) + cabeca/antebracos/maos MakeHuman, esqueleto Quaternius renomeado para os mesmos 53 nomes, mesmos 22 clipes. Os GLB da v1 (100% procedural, 49-55 mil tris) foram substituidos; o codigo da v1 continua em `outfit.py`/`build_character.py` (`--legacy` nao existe mais: usar o historico do git).
| Arquivo | GLB | Vertices | Triangulos | Juntas | Clipes | Materiais/Texturas |
|---|---|---|---|---|---|---|
| `warrior.glb` (LOD0) | 2,51 MB | 12.733 | 18.790 | 53 | 22 | 5 / 9 (JPEG) |
| `warrior_lod1.glb` | 0,69 MB | 6.411 | 8.502 | 53 | 0 | 5 / 9 (512-1024 px) |
| `mage.glb` | 2,48 MB | 12.057 | 18.194 | 53 | 22 | 5 / 9 |
| `mage_lod1.glb` | 0,67 MB | 6.034 | 8.258 | 53 | 0 | 5 / 9 |
| `ranger.glb` | 2,55 MB | 19.419 | 21.908 | 53 | 22 | 3 / 5 |
| `ranger_lod1.glb` | 0,94 MB | 13.431 | 12.556 | 53 | 0 | 3 / 5 |
(todos em `assets/characters_realistic/`; LOD0 < 25.000 tris e LOD1 < 16.000 tris sao verificados por `check_all.sh`.)
Cada `<id>.anim.json` lista clipes, frames e se sao loop (os mesmos 22 da v1: idle, walk, run, attack1-3, cast, cast_raise, cast_long, shoot, aim, hit, death, dodge, block, strafe_left/right, walk_back, interact, cheer, punch, jump; 24 fps). `_lod1.glb` tem a mesma skin de 53 juntas SEM animacoes: o engine troca a malha por distancia e usa o esqueleto/clipes do LOD0 (mesmos nomes e rest pose).
Previews (Cycles CPU): `docs/art/previews/characters_idle.png` (3 personagens, frente/3-4/costas) e `docs/art/previews/warrior_clips.png` (idle, walk, run, attack1, cast, hit).

## Decisao de via (DEC-0044)
Inspecao dos rigs (`~/art/q/bones.py`, `insp.py`): o pacote Quaternius Outfits e o Bestiary usam esqueleto estilo UE em T-pose com os MESMOS nomes do `game_engine` (pelvis, spine_01..03, neck_01, `Head`, clavicle/upperarm/lowerarm/hand, index/middle/ring/pinky/thumb_01..03, thigh/calf/foot/ball) mais juntas `*_leaf` e `root`: 65 juntas = 53 + 12 folhas (10 dedos + 2 `ball_leaf`). Renomeando `Head`->`head`, `root`->`Root` e descartando as folhas, o esqueleto Quaternius vira EXATAMENTE o contrato de 53 juntas do projeto. Alem disso, o pacote Outfits NAO traz cabeca, maos nem corpo base (so roupas; README Legacy: "only the head of the model is required"; o Universal Base Characters nao esta no zip) - o Peasant e um colete+calca sem cabeca/maos.
- **Via A (escolhida):** esqueleto/malhas Quaternius como base + cabeca, pescoco, antebracos, maos, olhos, cabelo e barba do MakeHuman deformados para o espaco Quaternius (LBS osso-a-osso: translacao junta->junta, rotacao por frame, escala por osso; a cabeca MH recebe `head_scale`/`head_offset` por spec) e re-pesados nos mesmos nomes. Os 22 clipes continuam via `retarget.py` sem alteracao (o alvo agora e T-pose como o KayKit: o retarget fica mais simples).
- **Via B (rejeitada):** manter corpo MakeHuman e transferir pesos para as roupas Quaternius: exigiria ajustar o corte/volume de cada peca ao corpo MH (corpo diferente em proporcao e A-pose vs T-pose), perderia o ajuste artesanal das pecas e nao reduziria a fusao de rigs; a via A mantem a roupa exatamente como o autor modelou.
Resultado: animado e funcional (22 clipes verificados visualmente: idle, walk, run, attack1, cast, hit sem estiramentos graves).

## Como regenerar (v2)
Dependencias: as da v1 (bpy 5.0.1, numpy scipy pillow, dados MPFB2 em `MPFB_DATA`) + `uv pip install --python ~/art/v311/bin/python meshoptimizer` (lib Python do meshoptimizer; o gltfpack nao foi usado).
```
export MPFB_DATA=~/art/src/mpfb2/src/mpfb/data
for c in warrior mage ranger; do
  python tools/art/build_quaternius.py data/art/characters/$c.json ~/art/outq --anim-src assets/third_party/kaykit_adventurers/Knight.glb
done                                                   # ~30 s por personagem (CPU 4 cores)
cp ~/art/outq/{warrior,mage,ranger}{.glb,_lod1.glb,.anim.json} assets/characters_realistic/
tools/art/check_all.sh
```
Fonte das pecas: `assets/third_party/quaternius_outfits_fantasy/` (13 pecas Male_Peasant/Male_Ranger .gltf+.bin, CC0; texturas reduzidas de 4096 para 2048 (cor) / 1024 (normal, ORM) PNG). Spec: bloco `quaternius` em `data/art/characters/<id>.json` (`parts[]` com `tint` {mult,sat,lift,wear}, `ratio`, `lock_border`, `weld_uv`, `sloppy`, `mirror`, `drop_bones`; `head_scale`, `head_offset`, `head_ratio`, `neck_squeeze`, `procedural` (cabelo/barba MH), `lod1_ratio`). O bloco `outfit` antigo e ignorado por `build_quaternius.py`.
Recolor: a textura atlas do Quaternius e tingida POR REGIAO UV de cada peca (mascara de triangulos) - cor = cinza + (cor-cinza)*sat, * mult, + lift, com ruido de desgaste. Texturas finais embutidas em JPEG (q88; cor 2048 / ORM e normal 1024 no LOD0; 1024/512 no LOD1).
LOD: `quaternius.simplify` (meshoptimizer `simplify_with_attributes`, metrica UV+normal, `LOCK_BORDER`); a malha do bracer do Ranger tem camadas coincidentes (nao-manifold) e exige `weld_uv` (une por posicao+UV) e nao passa de ~80% do original - por isso o Ranger e o mais pesado (21,9 mil tris).

### Monstros locais (Bestiary, licenca QAL - NAO versionar)
`tools/art/import_bestiary.py "<pasta com Imp.glb e Puglin.glb>" assets/third_party/quaternius_bestiary --anim-src .../Knight.glb` importa Imp (15,2 mil tris, 55 juntas) e Puglin (7,5 mil tris), renomeia `Head`->`head` e aplica os mesmos 22 clipes (retarget), gerando `imp_anim.glb`/`puglin_anim.glb` (+ `.blend`, `.anim.json`) so em `assets/third_party/quaternius_bestiary/` (no `.gitignore`; o manifesto tambem os ignora). Uso previsto: placeholders de bruto (Imp) e chefe (Puglin escalado/tingido) - nao ha como distribuir no repo; builds/CI precisam extrair os GLB de `tools/Bestiary...zip` (local, ignorado) antes. Previews desses modelos NAO foram versionados.

## Como regenerar (v1, historico; as dependencias/ambiente bpy continuam valendo)
Dependencias (VM Linux, Python do sistema 3.10 nao serve para bpy 5.x):
```
uv python install 3.11                       # baixa python-build-standalone (funcionou via GitHub releases)
uv venv --python 3.11 ~/art/v311
uv pip install --python ~/art/v311/bin/python bpy==5.0.1 numpy scipy pillow trimesh pygltflib
git clone --depth 1 https://github.com/makehumancommunity/mpfb2 ~/art/src/mpfb2   # so os DADOS (CC0) sao usados
export MPFB_DATA=~/art/src/mpfb2/src/mpfb/data      # commit usado: 232321450cb8f1090efb30dd70465c6749dc94d6
tools/art/build_all.sh ~/art/out ~/art/v311/bin/python      # ~55 s para os 3 (4 cores, ~0,7 GB RAM)
cp ~/art/out/{warrior,mage,ranger}.{glb,anim.json} assets/characters_realistic/
tools/art/check_all.sh                                       # valida com cgltf v1.15 (gcc)
```
Compile/rode **em disco local** (o mount do Windows nao permite `rm`/locks de git). `bpy` 5.0.1 existe so para cp311/cp313 (nao ha wheel cp310).
Um personagem: `python tools/art/build_character.py data/art/characters/warrior.json OUT [--no-anim] [--tex 1024]`.
Preview: `python tools/art/render_preview.py arquivo.glb out.png --engine cycles --action idle --frame 0 --views front,q,back [--zoom head]`
(a VM nao tem libEGL: Workbench/EEVEE nao rodam; Cycles CPU rende 320x400 em ~2 s).

## Arquitetura (tools/art/; v1 = base, ainda usada para cabeca/cabelo/olhos/pele/retarget)
- `build_quaternius.py` + `quaternius.py` (v2): le pecas glTF Quaternius sem Blender (numpy), recolor por regiao UV, simplificacao meshopt, transformacao MH->Quaternius (`build_transforms`/`warp`), LOD0/LOD1, export JPEG. `import_bestiary.py`: monstros locais (QAL).
- `mh_core.py` (numpy): le `base.obj`, targets `.target.gz`, `rig.game_engine.json`, `weights.game_engine.json`. Reescrito por nos a partir do formato dos dados: macro-targets (genero, idade, musculo, peso, altura, proporcoes; ver `macro.json`) + `details` (ex.: `torso/torso-vshape-incr`).
- `common.py`: corpo deformado em metros, pes em y=0, frente +Z (glTF); pesos de pele (top-4 normalizado), osso dominante, normais.
- `outfit.py`: roupas por **cascas** (faces do corpo selecionadas por osso dominante + plano, deslocadas na normal; herdam UV e pesos): tunica, calca, botas, luvas, braceletes, cinto, peitoral (metal), manto de pele, ombreiras, elmo, capuz, robe+saia conica, capa, aljava, cabelo (casca + cortina), barba. Novas pecas: adicionar funcao `p_*` e registrar em `BUILDERS`.
- `materials.py`/`texgen.py`: texturas procedurais (ruido de valor 3D rasterizado no espaco UV; pele com sobrancelha, labios, corar, barba rala, sujeira, cicatrizes; pano/couro/metal/pele-animal/cabelo/olho).
- `retarget.py`: clipes KayKit (CC0, `assets/third_party/kaykit_adventurers/Knight.glb`, 76 clipes) -> esqueleto MakeHuman `game_engine` (53 ossos, nomes estilo UE: pelvis, spine_01-03, neck_01, head, clavicle/upperarm/lowerarm/hand/dedos, thigh/calf/foot/ball). Metodo: rotacao-delta em espaco mundo aplicada a pose de repouso alinhada (T-pose KayKit vs A-pose MakeHuman); espinha/pescoco por slerp; dedos e clavicula herdam; translacao so no `pelvis`, escalada pela razao de alturas do quadril (2,5x). `Root` fica sem movimento.
- `export_glb.py`: exporta com skins + todas as acoes (um clip glTF por acao).
- `cgltf_check.c` / `check_all.sh`: teste de carga com cgltf v1.15 (a lib do `native/`).

## Validacao executada
`tools/art/check_all.sh` (2026-12-17) -> APROVADO para os 6 GLB (3 LOD0 + 3 LOD1): parse + `cgltf_validate`, 1 skin com 53 juntas, juntas obrigatorias, JOINTS_0 dentro do skin, soma de pesos = 1, TEXCOORD_0, imagens embutidas; LOD0: 22 clipes com canais e duracao > 0 e < 25.000 tris; LOD1: sem clipes e < 16.000 tris (flags novas `--max-tris`, `--min-clips 0` em `cgltf_check.c`). Renders Cycles inspecionados visualmente (idle/walk/run/attack1/cast/hit do guerreiro; 3 vistas dos 3 personagens).
NAO validado: carga real no Godot e no `native/` (ozz-animation, bgfx), desempenho no jogo, normais/tangentes no motor, escala vs. cenario (personagens ~1,8 m, cabeca MH escalada 1,12x), troca de LOD em runtime, mapeamento dos nomes `*_lod1.glb` no importador.

## Limites e lacunas (honestos)
1. **Prototipo**: roupas e botas (Quaternius) sao de boa qualidade, mas **rosto e cabelo MakeHuman sao o ponto fraco**: rosto generico/liso (sem normal map, 1024 px), cabelo procedural em "capacete" com franja serrilhada, barba do mago em bloco, pescoco e queixo com costura visivel contra a gola (pescoco MH afunilado por `neck_squeeze`), mancha clara perto da boca do ranger. Cabeca MH escalada para casar com o capuz estilizado (proporcao de cabeca grande).
2. **Silhueta**: so existem pecas Male Peasant/Ranger no pacote gratuito: guerreiro e mago sao o MESMO colete/calca recoloridos (vermelho / azul) + ombreiras/cintos/capuz do Ranger; nao ha armadura pesada nem manto/robe. "Sombrio" so via recolor (dessaturacao + desgaste). Variantes Female e as pecas pagas (Source) nao foram usadas.
3. Triangulos: LOD0 18-22 mil (ranger 21,9 mil por causa do bracer nao-manifold), LOD1 8-12,5 mil; o LOD1 do ranger e fraco (reducao de ~43%); cabeca/maos MH ja reduzidas a 40%/35% no LOD0 (dedos mais grossos/menos definidos). Sem LOD2/impostor.
4. Animacoes sao do KayKit retargeted (rig "chibi"): ataques 1-mao sem arma, pes deslizam um pouco (sem IK), morte/esquiva carregam movimento de raiz no `pelvis`; maos MH nao tem torcao correta em todos os clipes (verificado so por amostragem de frames). Deformacao de ombro/cotovelo por LBS: sem estiramentos graves nos frames vistos, mas a roupa Peasant (mangas curtas) mostra um antebraco MH ligeiramente grosso na manga.
5. Armas nao incluidas (attachment em `hand_r`/`hand_l`).
6. As pecas Quaternius usam textura atlas 4096 reduzida para 2048/1024 e embutida em JPEG; normais em JPEG (artefatos leves em baixo relevo). O pacote traz tambem versoes FBX/Unity e pecas Female que NAO foram copiadas.
7. Iluminacao do preview e arbitraria; cores sujeitas a ajuste no jogo.
8. `tools/*.zip` (os pacotes Quaternius originais) estao so no disco local (ignorados pelo git): para regenerar em outra maquina e preciso extrair de novo (ou usar as 13 pecas ja copiadas).

## Proximos passos sugeridos
1. Importar `assets/characters_realistic/*.glb` no Godot/`native/` e validar (ozz, bgfx, escala, troca de LOD).
2. Melhorar rosto/cabelo (hair cards modelados, dentes/boca, normal map) e/ou comprar o pacote Source do Quaternius (mais outfits, armaduras, partes separadas).
3. Ajustar animacoes por classe (ataques com arma, cast com cajado) e IK de pes; decidir se usa Imp/Puglin local como bruto/chefe (licenca QAL: so se o build puder extrair os GLB localmente).

# Pipeline de arte realista (MakeHuman CC0 + Blender/bpy)

Gera personagens humanos realistas, riggados e animados em GLB, 100% por script, a partir de `data/art/characters/<id>.json`.
Estado: **funcional e validado** para 3 personagens (Guerreiro, Mago, Patrulheiro). Qualidade: **prototipo avancado, nao arte final** (ver "Limites").

## Resultado entregue (medido, 2026-12-17)
| Arquivo | GLB | Vertices | Triangulos | Juntas | Clipes | Materiais/Texturas |
|---|---|---|---|---|---|---|
| `assets/characters_realistic/warrior.glb` | 4,06 MB | 30.257 | 54.820 | 53 | 22 | 9 / 11 PNG |
| `assets/characters_realistic/mage.glb` | 3,63 MB | 27.061 | 48.982 | 53 | 22 | 7 / 7 PNG |
| `assets/characters_realistic/ranger.glb` | 4,12 MB | 29.362 | 53.094 | 53 | 22 | 9 / 9 PNG |

Cada `<id>.anim.json` lista clipes, frames e se sao loop. Clipes (nomes canonicos): idle, walk, run, attack1, attack2, attack3, cast, cast_raise, cast_long, shoot, aim, hit, death, dodge, block, strafe_left, strafe_right, walk_back, interact, cheer, punch, jump (24 fps, 0,375 s a 2,5 s).
Texturas: pele 1024x1024 PNG; demais 512 (metal/rugosidade 256); olho/cabelo 256. Todas geradas por script (sem arquivo externo).
Previews renderizados (Cycles CPU): `docs/art/previews/characters_idle.png`, `docs/art/previews/warrior_clips.png`.

## Como regenerar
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

## Arquitetura (tools/art/)
- `mh_core.py` (numpy): le `base.obj`, targets `.target.gz`, `rig.game_engine.json`, `weights.game_engine.json`. Reescrito por nos a partir do formato dos dados: macro-targets (genero, idade, musculo, peso, altura, proporcoes; ver `macro.json`) + `details` (ex.: `torso/torso-vshape-incr`).
- `common.py`: corpo deformado em metros, pes em y=0, frente +Z (glTF); pesos de pele (top-4 normalizado), osso dominante, normais.
- `outfit.py`: roupas por **cascas** (faces do corpo selecionadas por osso dominante + plano, deslocadas na normal; herdam UV e pesos): tunica, calca, botas, luvas, braceletes, cinto, peitoral (metal), manto de pele, ombreiras, elmo, capuz, robe+saia conica, capa, aljava, cabelo (casca + cortina), barba. Novas pecas: adicionar funcao `p_*` e registrar em `BUILDERS`.
- `materials.py`/`texgen.py`: texturas procedurais (ruido de valor 3D rasterizado no espaco UV; pele com sobrancelha, labios, corar, barba rala, sujeira, cicatrizes; pano/couro/metal/pele-animal/cabelo/olho).
- `retarget.py`: clipes KayKit (CC0, `assets/third_party/kaykit_adventurers/Knight.glb`, 76 clipes) -> esqueleto MakeHuman `game_engine` (53 ossos, nomes estilo UE: pelvis, spine_01-03, neck_01, head, clavicle/upperarm/lowerarm/hand/dedos, thigh/calf/foot/ball). Metodo: rotacao-delta em espaco mundo aplicada a pose de repouso alinhada (T-pose KayKit vs A-pose MakeHuman); espinha/pescoco por slerp; dedos e clavicula herdam; translacao so no `pelvis`, escalada pela razao de alturas do quadril (2,5x). `Root` fica sem movimento.
- `export_glb.py`: exporta com skins + todas as acoes (um clip glTF por acao).
- `cgltf_check.c` / `check_all.sh`: teste de carga com cgltf v1.15 (a lib do `native/`).

## Validacao executada
`tools/art/check_all.sh` -> APROVADO para os 3: parse + `cgltf_validate`, 1 skin com 53 juntas, juntas obrigatorias (pelvis, spine_01, spine_03, head, upperarm_l, hand_r, thigh_l, foot_r), JOINTS_0 dentro do skin, soma de pesos = 1 em todos os vertices, TEXCOORD_0 em todas as malhas, imagens embutidas, 22 clipes com canais e duracao > 0 (inclui os 9 obrigatorios). Alem disso: reimportacao no Blender, pelves/pes conferidos numericamente por clipe (pes ~y=0 em idle; sem deslocamento espurio) e renders inspecionados visualmente (idle/run/attack/cast/hit/dodge/death).
NAO validado: carga real no Godot e no `native/` (ozz-animation, bgfx), desempenho no jogo, conversao para skeleton/animacao ozz (offline), escala vs. cenario.

## Limites e lacunas (honestos)
1. **Arte e prototipo**: rostos MakeHuman (genericos, sem normal map), bocas sem interior/dentes, sem cilios; pele sem subsurface/normal. Nao e "estilo ARPG sombrio" final.
2. **Repositorio de assets do MakeHuman (roupas, cabelo, pele, olhos) nao esta acessivel por git** (`makehuman-assets` retorna 404/credencial). Por isso roupas, cabelo e barba sao procedurais: bordas serrilhadas (selecao por vertice), cabelo parece "capacete", barba em bloco, robe sem fisica (a perna atravessa a saia em joelhadas altas), capa/aljava rigidas por pesos.
3. Triangulos altos (49-55 mil por personagem; corpo ~25 mil + cascas que duplicam o corpo). Falta LOD e remover do corpo as faces cobertas; `meshoptimizer` (ja no `native/`) pode simplificar. Maos/dedos pesados.
4. Animacoes sao do KayKit (estilizado, rig "chibi"): ataques de 1 mao sem arma, cadencia/pesos de golpe nao ajustados ao corpo realista; pes deslizam um pouco (escala de quadril 2,5x, sem IK); clipes de morte/esquiva carregam movimento de raiz no `pelvis`. `hit`/`cast` sao curtos.
5. Armas nao incluidas (usar attachment na junta `hand_r`/`hand_l`).
6. Texturas procedurais simples; Material Maker nao foi usado (sem CLI headless verificada). Se quiser texturas autorais: passo manual no Windows (exportar PNG e trocar em `materials.py`/`outfit.py`).
7. Iluminacao do preview e arbitraria; cores sujeitas a ajuste no jogo.

## Proximos passos sugeridos
1. Decidir pipeline de import no native (GLB->ozz offline) e rodar `cgltf_check` + carga ozz.
2. Obter/baixar manualmente o pacote `makehuman-system-assets` (CC0) e usar cabelo/roupas reais; ou modelar pecas no Blender.
3. Reduzir poligonos (remover faces cobertas, LOD1 com meshopt), normal maps, dentes/interior da boca.
4. Ajustar animacoes por classe (ataques com arma, cast com cajado) e IK de pes.

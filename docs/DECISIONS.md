# Registro de decisões

Formato por decisão: ID, data, contexto, opções consideradas, escolha, consequências, responsável/aprovação.

---

## DEC-0001 — Versão da engine Godot 4.7.2-stable
- **Data:** 2026-10-31
- **Status:** VERSÃO VERIFICADA (2026-10-31); export templates pendentes
- **Verificado:** `Godot_v4.7.2-stable_win64_console.exe --version` retornou `4.7.2.stable.official.ed1daf0bf` (informado pelo proprietário).
- **Contexto:** Os binários `Godot_v4.7.2-stable_win64.exe` e `Godot_v4.7.2-stable_win64_console.exe` estão na raiz do projeto. A versão foi inferida apenas do nome dos arquivos. O binário não executa no ambiente Linux usado pelo agente, portanto `--version` não foi rodado.
- **Opções consideradas:**
  1. Fixar 4.7.2-stable com base no nome do binário, pendente de confirmação.
  2. Adiar a fixação até verificar a versão por execução.
- **Escolha:** Registrar 4.7.2-stable como versão-alvo provisória (opção 1), sujeita a confirmação.
- **Consequências:** README e documentação citam 4.7.2-stable como não verificada. Export templates não registrados nem verificados. Se a verificação divergir, atualizar README e este registro.
- **Verificação necessária:** no Windows, executar `Godot_v4.7.2-stable_win64_console.exe --version` e registrar a saída aqui, junto com a versão dos export templates.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0002 — GitHub/Vercel: conexão manual pelo proprietário
- **Data:** 2026-10-31
- **Status:** PROPOSTA
- **Contexto:** O roadmap (seção 8) define que a etapa E0 inclui documentação e Git local, e que a conexão de contas GitHub/Vercel é ação manual do proprietário. A Vercel serve frontend/site/painel e funções HTTP; não hospeda o servidor Godot ENet/UDP.
- **Opções consideradas:**
  1. Agentes configuram GitHub/Vercel (exige credenciais e autorização específica).
  2. Proprietário conecta manualmente as contas; agentes só documentam.
- **Escolha:** Opção 2.
- **Consequências:** Nenhum projeto Vercel, deploy, push ou token é criado/registrado por agentes na E0. O servidor Godot e o PostgreSQL ficam em infraestrutura separada.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0003 — Câmera top-down: ortográfica inclinada como padrão (E1)
- **Data:** 2026-10-31
- **Status:** PROPOSTA — aguarda aprovação visual do proprietário (gate do E1)
- **Contexto:** O E1 exige comparar câmera ortográfica inclinada e perspectiva de baixa distorção e aprovar câmera, escala e unidade de mundo antes de produzir assets.
- **Opções consideradas:**
  1. Ortográfica, yaw 45°, pitch 50°, tamanho 14.
  2. Perspectiva de baixa distorção, FOV 28.
- **Escolha provisória:** Opção 1 como padrão; F3 alterna para a opção 2 na arena de teste.
- **Consequências:** Unidade de mundo 1 = 1 m, personagem ~1,8 m. A comparação NÃO foi observada visualmente pelos agentes (execução headless); a escolha final depende de o proprietário testar no editor.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0004 — Multiplayer: servidor autoritativo por input, protocolo v1 (E3)
- **Data:** 2026-10-31
- **Status:** PROPOSTA — aguarda revisão humana do protocolo (roadmap/AGENTS)
- **Contexto:** E3 exige dois clientes na mesma sessão com validação server-side.
- **Opções consideradas:** (1) cliente envia posição e servidor valida; (2) cliente envia só input e o servidor simula.
- **Escolha provisória:** opção 2 (`shared/contracts/network_protocol.md`), ENet, tick 30 Hz, snapshots 15 Hz.
- **Consequências:** o cliente nunca decide posição/dano; predição local simples com reconciliação. Valores de tick/snapshot ainda não medidos em CPU/banda.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0005 — Backend em Node.js/TypeScript; API deployável como Vercel Functions; PostgreSQL externo (E4)
- **Data:** 2026-10-31
- **Status:** APROVADA pelo proprietário (linguagem); hospedagem do banco pendente
- **Contexto:** A arquitetura previa Go como decisão provisória e exige registrar a escolha antes de implementar autenticação. O addendum Vercel permite API HTTP em Functions, mas mantém PostgreSQL em serviço externo e o servidor Godot (ENet/UDP) fora da Vercel.
- **Opções consideradas:** Go; Node/TypeScript; Python/FastAPI.
- **Escolha:** Node.js 22 + TypeScript (proprietário escolheu). API em handlers Web-standard (`Request` → `Response`), adaptáveis a Vercel Functions e a servidor Node local.
- **Banco:** PostgreSQL. Em dev/teste: PGlite (Postgres em WASM, dentro da pasta do projeto, sem instalar nada no sistema). Produção/staging: Postgres gerenciado (ex.: Neon via Marketplace da Vercel) conectado manualmente pelo proprietário via `DATABASE_URL` (segredo, fora do repositório).
- **Consequências:** mesmas migrações SQL numeradas em todos os ambientes; `node_modules` nativo é por plataforma (rodar `npm ci` no Windows). Nenhum deploy, conta ou segredo é criado por agentes.
- **Responsável/aprovação:** Proprietário do projeto.

---

## DEC-0006 — Quests e diálogo: dados em JSON, estado em coluna jsonb, conclusão atômica com a recompensa (E5.1)
- **Data:** 2026-10-31
- **Status:** PROPOSTA — aguarda revisão humana (contrato de rede e esquema do banco)
- **Contexto:** E5.1 precisa de quests/diálogo data-driven, progresso só por eventos do servidor, recompensa idempotente e persistência por personagem.
- **Opções consideradas:** (a) quests/diálogo como `.tres` vs JSON; (b) estado em tabelas novas vs coluna jsonb em `characters`; (c) conclusão pelo checkpoint vs pela recompensa; (d) subir `Protocol.VERSION` vs extensão aditiva.
- **Escolha provisória:** (a) JSON em `data/quests|dialogues|npcs|areas` (o backend e as ferramentas leem os mesmos arquivos; catálogo derivado em `shared/content_schemas/quests.json`); (b) coluna `characters.quests jsonb` (migração 0003, aditiva): estado pequeno, sempre lido com o personagem, mesma `revision`/lock; (c) `completed` é somente-servidor: só `POST …/rewards` com `quest_id` o altera, na MESMA transação que paga xp/itens (reenvio com a mesma chave devolve o original; chave nova para quest concluída => 409 `quest_already_completed`), e o checkpoint ignora tentativas de concluir/desfazer; (d) 4 RPCs novos sem mudar a versão do protocolo.
- **Consequências:** impossível pagar duas vezes ou concluir sem pagar; o backend valida a recompensa contra o catálogo (`quest_reward_mismatch`). Pré-requisitos não são revalidados no backend (o servidor de sessão é confiável). Remover uma quest do conteúdo faz o jogo descartá-la ao carregar (a conclusão no banco é preservada). Se o inventário estiver cheio na entrega, a quest fica "pronta" no banco e o jogador repete a entrega.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0007 — Mundo de Greenwood: zonas no mesmo espaço físico, modo opt-in, interesse por zona (E5.3)
- **Data:** 2026-10-31
- **Status:** PROPOSTA — aguarda revisão humana (padrão do servidor e contrato de rede)
- **Contexto:** E5.3 precisa de hub/selvagem/ruínas conectados, puzzle cooperativo, transição, respawn e chefe, sem quebrar a arena do E1/E3 nem o protocolo v2.
- **Opções consideradas:** (a) um mundo contínuo vs zonas separadas; (b) um `PhysicsServer` por zona vs um espaço com zonas afastadas; (c) tornar o mundo o padrão vs opt-in; (d) subir `Protocol.VERSION` vs eventos aditivos.
- **Escolha provisória:** (a) zonas ligadas por portais; (b) mesmo espaço físico com zonas a >= 20 m umas das outras (centros 0/200/400 m), pertencimento por jogador/inimigo; hub sempre carregado, demais sob demanda e descarregadas após 12 s vazias; (c) `--world greenwood` opt-in, padrão arena; (d) eventos 8..11 aditivos e snapshots filtrados por zona + raio de 50 m.
- **Consequências:** nenhum RPC novo; arena e testes antigos intactos; puzzle/chefe reiniciam ao descarregar (sem softlock); jogadores de outras zonas não aparecem nos snapshots. Trocar o padrão para o mundo é uma linha em `server_main.gd`.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0008 — Loot individual opt-in e crafting com otimismo + desfazer, sem nova migracao (E5.4)
- **Data:** 2026-10-31
- **Status:** PROPOSTA — aguarda revisão humana (economia, contrato de rede e persistência)
- **Contexto:** E5.4 exige loot por participante, visível só ao dono, coleta idempotente, e crafting server-side atômico.
- **Opções consideradas:** (a) loot individual como padrão vs opt-in; (b) semente pública (`session_seed`) vs privada; (c) craft só após resposta do backend vs otimista com desfazer; (d) nova tabela vs reuso de `reward_claims`.
- **Escolha provisória:** (a) opt-in (`individual_loot`, ligado em `--world` não-arena) para não alterar o comportamento do E2–E4; (b) semente-base privada por servidor (`loot_seed` ou aleatória), RNG por (inimigo, jogador) injetável; (c) o servidor aplica na memória, bloqueia o autosave daquele personagem e enfileira `POST /craft` na fila serializada; recusa definitiva desfaz, resultado desconhecido recarrega do banco; (d) reuso de `reward_claims` (sem migração 0004).
- **Consequências:** sem novos RPCs de coleta; XP passa a ser dado a todo participante elegível no modo individual (antes era só do matador); adds invocados não dão loot/XP no modo individual. Risco residual: desconexão com craft em voo que depois falha deixa o checkpoint final com estado otimista (ver docs/E5_LOOT_CRAFTING.md).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0009 — Snapshot compacto por capacidade, particionado e mesclado no cliente; legado preservado (E5.7)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (contrato de rede, orçamento de MTU, quantização)
- **Contexto:** o risco alto #1 do gate E5.6: `s_snapshot` legado (Dictionary com chaves string, ~240 B/entidade) chegava a 4912 B (chefe, 4 jogadores) e 4456 B (ruínas) contra um MTU de payload de 1392 B; acima disso o ENet fragmenta `unreliable` e perder um fragmento descarta o snapshot inteiro.
- **Opções consideradas:** (a) só codificação compacta; (b) só particionar o formato legado em várias mensagens; (c) as duas coisas; (d) substituir o `s_snapshot` (subir `VERSION`) vs RPC novo negociado por capacidade; (e) estado compartilhado entre mensagens (tabela de tipos enviada uma vez, deltas) vs partes autocontidas; (f) entregar snapshot parcial vs descartar tick incompleto.
- **Escolha provisória:** (c)+(d)+(e)+(f): `c_caps(caps)` reliable após o welcome; `s_snapshot_c(tick, last_seq, part, parts, blob)` unreliable_ordered para quem declara `CAP_SNAPSHOT_COMPACT`, legado para os demais (`VERSION` continua 2; kill-switch `--compact-snapshots 0`). Blob binário (posição 1 cm `s16` relativa a uma origem por parte, yaw `u16`, hp/max_hp inteiros em varint, `type`/`atk` por índice de tabela *por parte*, `phase`/`atk` só quando != padrão). Cada parte é autocontida (sem estado entre pacotes unreliable, então perda/duplicação/reordenação não corrompem nada). Particiona por orçamento de 1200 B de blob (<= 16 partes); o cliente só entrega o snapshot com todas as partes do tick (parte perdida ⇒ tick descartado, mesma semântica do legado). Interesse (AOI/zona/pickups do dono) segue por peer, aplicado antes de codificar. Só a codificação já dá ~10x (30 entidades: 7216 → 620 B); o particionamento é a garantia de teto (256 entidades = 4 partes, maior mensagem 1236 B <= 1392 B), e custou pouco por reutilizar a mesma estrutura de mensagem.
- **Consequências:** medido: `party` 4912 → 792 B/mensagem e `ruins` 4456 → 400 B, 0 mensagens acima do MTU; erro de posição <= 0,87 cm (abaixo da zona morta de 5 cm da reconciliação), yaw <= 4,8e-5 rad, hp inteiro (vivo nunca vira 0). Custos: dois formatos para manter (o legado só sai quando todos os clientes migrarem — decisão futura); `NetRpc` ganhou 2 RPCs, então servidor e cliente precisam ser atualizados juntos (mesma limitação do `s_inventory`); quantização de hp/posição vale também para a UI de grupo e o BossBar (proporção); mais CPU no servidor para codificar por peer (não medida isoladamente; o harness `party` não apresentou atraso). Não validado em rede real com perda.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0010 — Classes como JSON validado em `data/classes`, catálogo derivado para o backend; habilidades seguem em `.tres` (E6.1)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (modelo de conteúdo; contrato com o backend)
- **Contexto:** o GDD pede 3 classes (Guerreiro, Mago, Patrulheiro) com 3 especializações cada, "uma classe e uma especialização por classe" no vertical slice, e a arquitetura exige conteúdo data-driven com IDs estáveis e referências validadas (AGENTS §8). O backend precisa conhecer as classes para validar `class_id` e criar o personagem com os stats base certos.
- **Opções consideradas:** (a) `Resource` `.tres` por classe; (b) JSON por classe lido por Godot e pelo backend (como quests, DEC-0006); (c) tabela de classes no banco.
- **Escolha provisória:** (b). `data/classes/<id>.json` (fonte de verdade; `class_id`, recurso stamina/mana, `base_stats`, `growth_per_level`, 4 slots → ids de habilidade, especializações `{id, display_name, tags, planned}`), lido por `ClassDef`/`ClassCatalog`, com `tools/gen_classes_catalog.mjs` gerando `shared/content_schemas/classes.json` (`--check` em testes) e validando referências (habilidade existe em `data/skills`, tipo certo por slot, ataque básico sem custo, habilidade exclusiva por classe, especializações únicas, ao menos uma especialização inicial). As habilidades continuam `SkillData` `.tres` (ganharam campos de projétil e `tags`). Uma especialização inicial por classe (`berserker`, `elementalist`, `hunter`) e as outras 6 `planned: true`, **sem mecânica nem seleção** nesta etapa.
- **Consequências:** adicionar classe/habilidade = dados + regenerar catálogo, sem migração. Dois leitores do mesmo JSON (GDScript e TypeScript) mantidos em paridade por teste. Especialização ainda não é escolhida nem persistida (E6.x: árvore de talentos). `move_speed` por classe existe como stat, mas o `Player` ainda não o consome (movimento segue fixo).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0011 — Classe imutável por personagem em `characters.class_id`; migração 0004 (default + CHECK); stats base na criação (E6.1)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (schema persistente, regra de economia/progressão)
- **Contexto:** `characters.class_id text NOT NULL` já existia desde a 0001 e a API só aceitava `warrior`. Era preciso aceitar as 3 classes sem quebrar saves (AGENTS §2.12) e sem mexer no formato do estado (`schema_version` 1).
- **Opções consideradas:** (a) nova coluna/tabela de classe; (b) reaproveitar a coluna existente com migração de endurecimento; (c) guardar a classe dentro do `state` do checkpoint.
- **Escolha provisória:** (b). Migração `0004_character_class_default.sql` (aditiva, idempotente): normaliza para `warrior` só ids malformados, `DEFAULT 'warrior'`, `CHECK` de formato de id; a validação contra o catálogo é da aplicação (novas classes não exigem migração). A classe é escolhida **só** na criação (`POST /v1/characters`, validada contra `classes.json`) e nunca muda; fica **fora** do checkpoint (o backend já rejeita campo desconhecido no estado) e chega ao servidor Godot em `GET /internal/characters/:id`. Personagem novo nasce com `characters.stats` = `base_stats` da classe (guerreiro = os stats históricos, então saves existentes não mudam); o crescimento por nível vem da classe no servidor (`PlayerLoadout.apply_class`). Plano de rollback em `backend/migrations/README.md`.
- **Consequências:** não há troca de classe/respec de classe (decisão de produto pendente). Rebalancear `base_stats` de uma classe não altera personagens já criados (valem os stats gravados); o crescimento por nível, sim, vale para todos. `class_id` desconhecido vindo do backend faz o servidor Godot recusar a entrada (`REJECT_NOT_AUTHENTICATED`) em vez de improvisar.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0012 — Habilidades permitidas decididas no servidor por slot fixo + `s_class` aditivo só para o dono (E6.1)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (contrato de rede e limite de 4 habilidades)
- **Contexto:** o cliente nunca pode decidir habilidades permitidas (AGENTS §2.8, §6). O protocolo v2 tem 4 bits de ação (ataque, skill_1, skill_2, esquiva).
- **Opções consideradas:** (a) mais bits de ação (até 6 habilidades) já agora; (b) manter 4 bits e deixar o servidor resolver cada bit pela classe; (c) o cliente envia `skill_id`.
- **Escolha provisória:** (b). O servidor aplica a classe no join (`PlayerCombat.apply_class`: troca os 4 slots e restringe `try_use` aos ids da classe; recusa `not_allowed` sem custo/cooldown); o cliente continua enviando só bits. Novo RPC aditivo `s_class({class_id})` (reliable, só o dono) alimenta o HUD (`SkillBar`); `VERSION` continua 2 e a máscara de ações (15) não muda — bit desconhecido continua rejeitado. Sem backend (bots/dev) vale `ServerSettings.default_class_id` (`--default-class`, só servidor); o guerreiro mantém os stats da cena (E1–E5 intactos).
- **Consequências:** 4 habilidades por classe nesta etapa (faixa 4–6 do roadmap, no piso); passar disso exige bits novos (aditivos). O RPC novo vale a mesma ressalva de `s_inventory`: servidor e cliente atualizados juntos. O cliente remoto não escolhe nem vê classe de outros jogadores (só a própria).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0013 — Projétil de habilidade como `SkillProjectile` varrido, só no servidor; áreas à distância por `hitbox_offset` (E6.1)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (combate/rede/apresentação)
- **Contexto:** Mago e Patrulheiro precisam de projéteis e áreas; o servidor roda a física a 30 Hz e o `Hitbox` do E2 é uma área presa ao jogador.
- **Opções consideradas:** (a) reaproveitar `Hitbox` movendo-o; (b) estender o `Projectile` inimigo; (c) novo `SkillProjectile` (Area3D sem polling de overlap) com consulta de forma por sub-passo.
- **Escolha provisória:** (c). `SkillData` ganhou `projectile_speed/range/pierce` e `tags` (projétil = ataque com esfera, `hitbox_size.x` = raio); `PlayerCombat` o cria na fase ACTIVE com dano = ataque × multiplicador calculado no servidor. O movimento é varrido em sub-passos de no máximo o raio (`intersect_shape` na camada `ENEMY_HURT`), então não atravessa alvos a 30 Hz; um `StaticBody` do mundo (raio) o consome; cada alvo leva um golpe por projétil (dedupe por `hit_id`, como o `Hitbox`); `pierce` = alvos adicionais. Áreas (`frost_nova`, `arrow_rain`) são esferas com `hitbox_offset` (a distância). Esquivas/mobilidade (`blink`, `roll`) usam o `DODGE` existente (deslocamento + i-frames).
- **Consequências:** o cliente **não** renderiza projéteis (não são entidades de snapshot): vê só o efeito (vida, números de dano) — apresentação de projétil/áreas fica para quando houver arte/eventos cosméticos. Limite de velocidade 40 m/s e alcance 40 m na validação. Acertos além de `pierce` no mesmo sub-passo são ignorados (ordem de sobreposição). Balanceamento dos números é provisório (sem medição de DPS/uso).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0014 — Árvore de talentos como JSON validado por classe, catálogo derivado para o backend; modificadores de habilidade como dado (E6.2)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (modelo de dados e balanceamento)
- **Contexto:** a especialização e a árvore precisam produzir builds com resultados diferentes sem tocar nos `.tres` compartilhados das habilidades e sem o cliente decidir nada.
- **Opções consideradas:** (a) talentos em código; (b) mutar o `SkillData` carregado; (c) JSON por classe em `data/talents` + curva em `_progression.json`, agregado por jogador e resolvido em tempo de uso sobre uma cópia.
- **Escolha provisória:** (c). 15 nós por classe (genéricos da classe + nós da especialização inicial; tiers `small`/`notable`, 1 `mastery` por árvore), grafo acíclico com `requires` e `min_points_spent`, `cost` e `max_rank`. Efeitos: `stat` (por rank) ou `skill_mod` (`damage`, `extra_projectiles`, `area`, `duration`, `cost`, `convert`, `condition`, `synergy`). `SkillMods.collect` agrega ao mudar a build; `SkillMods.resolve` roda no `try_use` e devolve uma cópia (`duplicate`) — o recurso compartilhado nunca muda. Bônus de dano somam-se entre si e multiplicam o multiplicador base; custo/cooldown têm piso de 25%, área 25%–300%, extras no máximo 6. `tools/gen_talents_catalog.mjs` valida tudo e gera `shared/content_schemas/talents.json` (`--check`) para o backend; testes comparam Godot x catálogo.
- **Consequências:** `damage_type` (conversão elemental) é gravado no golpe/projétil mas ainda não há resistências por inimigo — o efeito atual da conversão é o bônus de dano. Números são provisórios (sem medição de DPS). Novas classes exigem um arquivo em `data/talents` (o gerador falha se faltar).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0015 — Talentos persistidos só pelo backend (coluna `characters.talents`, migração 0005), aplicação pessimista e custo de respec em itens (E6.2)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (economia, persistência e janela de duplicação)
- **Contexto:** os talentos valem poder; o checkpoint do servidor de jogo não pode ser caminho para forjá-los, e não existe moeda no jogo.
- **Opções consideradas:** (a) talentos dentro do `state` do checkpoint; (b) tabela própria; (c) coluna jsonb no personagem, alterada apenas por `POST /internal/characters/:id/talents`.
- **Escolha provisória:** (c). Migração `0005_character_talents` (aditiva, idempotente, `DEFAULT '{}'` + CHECK de objeto; rollback documentado). O endpoint trava a linha (`FOR UPDATE`), exige `X-Session-Id` (fencing) e chave reservada `talent:<sessão>:<n>:<personagem>`, é idempotente via `reward_claims` (replay devolve o mesmo resultado; mesma chave com outro conteúdo = 409), valida pontos pelo NÍVEL do banco, pré-requisitos, `max_rank`, classe e especialização, aceita `expected_revision` opcional e grava com `revision + 1`. O checkpoint rejeita o campo `talents` (400/422) e nunca o apaga. O servidor de jogo aplica na memória só DEPOIS da confirmação (pessimista); recusa definitiva do banco não altera nada. **Respec:** custa `scrap_material` x3 (configurável em `_progression.json`) tirados do inventário na mesma transação e só vale em zona segura (hub `sticky`; sem mundo/arena de desenvolvimento vale sempre) — a zona é regra do servidor de sessão, o backend não conhece zona. O custo sai do inventário em memória ANTES de enfileirar (autosave não repõe) e é devolvido se o banco recusar de forma definitiva.
- **Consequências:** janela residual: se o jogo cair entre o respec confirmado e o checkpoint seguinte, o inventário persistido já reflete o custo (o backend o cobrou), então não há duplicação; a janela oposta (itens removidos em memória e backend sem resposta) recarrega o personagem do banco. Nível em memória acima do do banco pode gerar `no_points` do backend (o banco é a verdade). Sem moeda, o custo em item é provisório.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0016 — Protocolo de talentos aditivo (`c_talent_cmd` / `s_talents`), um comando por vez com anti-replay por `req_id` (E6.2)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (contrato de rede)
- **Contexto:** o cliente precisa pedir alocação/escolha/reset e ver o estado, sem decidir pontos nem stats.
- **Opções consideradas:** (a) enviar o estado desejado; (b) um comando por mensagem com `req_id`; (c) piggyback no snapshot.
- **Escolha provisória:** (b), `VERSION` continua 2. Detalhes e códigos em `shared/contracts/network_protocol.md`. Rate limit próprio (2/s, rajada 4), validação estrita, `busy` enquanto um comando está em voo, estado reenviado só ao dono quando muda (join, comando, nível, recarga).
- **Consequências:** o bônus de vida/ataque chega ao cliente pelo caminho normal (snapshot/HUD), não pelo `s_talents`. Servidor e cliente precisam ser atualizados juntos.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0017 — Instância de item (raridade + affixes) guardada ao lado da base, em `inst jsonb`, migração 0006 (E6.3)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (modelo de dados e economia)
- **Contexto:** raridades e affixes precisam de identidade por item (`uid`), persistência compatível com saves antigos e nenhum caminho para o cliente ou o checkpoint forjarem poder.
- **Opções consideradas:** (a) tabela própria de instâncias com FK; (b) trocar `item_id` por um id composto; (c) coluna `inst jsonb` NULLable em `character_inventory` e `character_equipment`, com a base ainda em `item_id`.
- **Escolha provisória:** (c). Migração `0006_item_instances` aditiva e idempotente (`IF NOT EXISTS`, CHECK só se ausente, índices únicos parciais por `(character_id, inst->>'uid')`, sem backfill: `NULL` = item simples/Comum). As regras (orçamento, faixas, slots) vivem em `shared/content_schemas/items.json` e são aplicadas pelo backend (`parseInstance`, espelho de `ItemRules.validate_instance`); o banco garante só a forma e a unicidade. Instâncias só nascem em `POST /rewards` com chave `loot:`; o checkpoint apenas as move (`unknown_instance`/`instance_modified`). Rollback documentado em `backend/migrations/README.md` (destrutivo para os affixes: exige backup).
- **Consequências:** cada instância ocupa 1 slot (não empilha); itens com affixes ficam fora de receitas. A unicidade entre inventário e equipamento é checada na transação (não por índice). Se o jogo cair entre o loot coletado e o próximo checkpoint, a recompensa já persistida garante a posse (sem duplicar, pela chave).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0018 — Itens únicos como itens simples (`ItemData`) com efeitos autorados em dado, reaproveitando `SkillMods` e `StatBlock` (E6.3)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (balanceamento e design dos únicos)
- **Contexto:** os únicos precisam de efeito legível, condição de obtenção e drop em dados, sem sistema paralelo e sem serem obrigatórios.
- **Opções consideradas:** (a) scripts por item; (b) únicos como instâncias com affixes fixos; (c) `ItemData` + `_uniques.json` com `effects[]` no formato `skill_mod` dos talentos e `obtain` (nível mínimo + chance por tabela de loot).
- **Escolha provisória:** (c). Efeito curinga `skill:"*"` mesclado em `PlayerCombat.mods_for` (exceto esquiva), stats fixos no `.tres`. Os 5 únicos são placeholders de teste (3 slots, efeitos de dano condicional, área, custo, projétil, conversão).
- **Consequências:** únicos não rolam affixes e não aceitam instância (validação os recusa). Números provisórios; `damage_type` ainda sem resistências por inimigo (conversão = marcação + dano).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0019 — Equipar pela rede: `c_equip_cmd`/`s_equip` aditivos, `inst`/`equipment_inst` só ao dono, snapshot compacto intacto (E6.3)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (contrato de rede)
- **Contexto:** o cliente precisa pedir equipar/desequipar e ver os affixes sem decidir nada e sem aumentar o custo por entidade do snapshot.
- **Opções consideradas:** (a) estender o snapshot; (b) enviar a instância em todo evento; (c) comando por índice + base esperada, instância completa só em `s_inventory`/`EVENT_PICKUP` ao dono.
- **Escolha provisória:** (c), `VERSION` continua 2. `c_equip_cmd(req_id, op, index, item_id)` com rate limit (4/s, rajada 8), anti-replay por `req_id`, `busy` com craft/talento em voo, recusas de regra de jogo viram `s_equip(EQUIP_ERROR, code)` sem punir o peer; payload inválido conta como abuso. Limite de 512 bytes por instância (cabe no MTU de `s_inventory` com folga).
- **Consequências:** servidor e cliente devem ser atualizados juntos (mesma ressalva dos RPCs anteriores). O índice é o da pilha no servidor; a base esperada protege contra corrida de inventário.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

---

## DEC-0020 — Gancho de teste `--loot-test-force <raridade>` (só com `ELDERVALE_TEST_MODE=1`) para integração determinística (E6.3)
- **Data:** 2026-11-01
- **Status:** PROPOSTA — aguarda revisão humana (superfície de teste no servidor)
- **Contexto:** a integração real precisa de um item rolado a cada abate, mas a raridade é probabilística.
- **Opções consideradas:** (a) abater até sair sorte; (b) semente fixa de loot; (c) forçar a raridade e garantir um equipamento por rolagem, mantendo affixes/valores rolados pelo servidor normalmente.
- **Escolha provisória:** (c), no mesmo padrão dos `--test-*` existentes: sem `ELDERVALE_TEST_MODE=1` o argumento é ignorado com aviso e nunca vale em produção. Não toca a validação (a instância forçada é validada como qualquer outra).
- **Consequências:** a integração valida a rolagem real (orçamento/faixas), mas não a distribuição de raridade (coberta pelo teste unitário).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.


## DEC-0021 — Descobertas de exploração no jsonb `characters.quests` (sem migração 0007)
- **Contexto:** E6.4 precisa persistir pontos descobertos por personagem.
- **Opções consideradas:** (a) tabela nova (migração 0007); (b) lista opcional `discovered` no jsonb `quests` existente.
- **Escolha provisória:** (b). Somente-servidor (checkpoint não cria/remove), saves antigos válidos, sem DDL. A unicidade vem de `reward_claims` (`explore:<poi>:<personagem>`).
- **Consequências:** sem consulta relacional por POI; se isso for necessário, migrar depois (0007) com rollback documentado.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0022 — Descoberta automática por proximidade, decidida só no servidor
- **Opções consideradas:** (a) RPC do cliente "descobrir"; (b) varredura no tick pela posição autoritativa.
- **Escolha provisória:** (b): sem novo RPC, sem superfície de forja; protocolo aditivo (`QUEST_DISCOVERED=8`, `VERSION` continua 2).
- **Consequências:** custo O(pontos da zona) por jogador por tick (9 pontos no total, desprezível); interação ativa (apertar E) fica para futuro.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0023 — Objetivos `craft` e `discover`
- **Escolha provisória:** `craft` soma a quantidade produzida do item alvo enquanto a quest está ativa; `discover` exige `required` = 1 e já conta se o ponto foi descoberto antes de aceitar.
- **Consequências:** o gerador de catálogos e o backend validam os dois tipos; quests antigas não mudam.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0024 — Validador de conteúdo em Node sem dependências
- **Escolha provisória:** `tools/validate_content.mjs` reutiliza os geradores `tools/gen_*_catalog.mjs`; saída 0/1/2; testado por vitest com corrupções (negativos). Roda sem Godot/banco.
- **Consequências:** regras de conteúdo novas devem ser acrescentadas ao validador; não substitui os testes Godot.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0025 — Recompensas únicas/raras do arco E6.4
- **Escolha provisória:** `gw_thorn_hunt` concede `sword_rare` e `gw_rootsong` concede `unique_featherknot` (únicos por personagem pela chave `quest:<id>:<personagem>`); `poi_wild_thorn_relic` concede `amulet_vigor`. Os valores de xp são provisórios de balanceamento.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0026 — Simulador de balanceamento headless com faixas-alvo em dados (E6.5)
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana (as faixas-alvo são de design)
- **Contexto:** o E6 pede "balanceamento de XP/dano/loot" e "medir distribuição de builds e uso de habilidades" sem playtest disponível; ajustes por intuição não são reproduzíveis.
- **Opções consideradas:** (a) planilha fora do repositório; (b) instrumentar só partidas reais; (c) simulador determinístico no Godot que reutiliza as classes reais do jogo (`StatCalculator`, `SkillMods`, `ItemRoller`, `LootManager`, `DamageCalculator`) com parâmetros e faixas-alvo em `data/balance/balance_config.json`.
- **Escolha provisória:** (c): semente fixa, sem rede, saída JSON (`docs/balance/e6_*.json`) + tabelas Markdown (`tools/balance/balance_report.py`) e 67 critérios avaliados. O modelo é relativo (classe×classe, build×build, antes×depois); não substitui playtest.
- **Consequências:** mudar uma faixa ou premissa é editar dado, sem tocar em código; os testes (`tests/e6_balance/`) falham se os dados atuais violarem as faixas. As faixas foram propostas pelo agente e precisam de revisão do proprietário; algumas fórmulas de critério foram refinadas após ver resultados ruidosos (registrado em `docs/E6_BALANCE.md`, seção 3).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0027 — Ajustes de balanceamento do E6.5 feitos só em dados e sem mexer em stats persistidos
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana (números de design)
- **Contexto:** a medição dos dados originais reprovou 9 de 67 critérios (únicos dominantes, chefe curto demais, drops raros/únicos fáceis demais, `arrow_rain` dominada).
- **Escolha provisória:** vida do chefe 1200→1800; `arrow_rain` 1,7→2,0; emberfang (ataque 9→5, +25%→+20%); twin_quiver (50%→30%); chances de únicos reduzidas; `tier_weight_mult` do chefe (épico 6→3, lendário 15→3, místico 30→1); três tabelas de loot de inimigos comuns reduzidas. Nenhum `base_stats`/`growth_per_level` de classe nem a curva de XP mudou. Lista completa com antes→depois em `docs/E6_BALANCE.md`, seção 4.
- **Consequências:** saves existentes continuam válidos (stats finais recalculados dos mesmos dados); instâncias já guardadas de únicos passam a valer os números novos do dado (mais fracos) — aceitável pré-lançamento. Guarda automatizada em `tests/e6_balance/test_balance_data.gd`.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0028 — Telemetria essencial por contadores em memória e linha de log `[metrics]`
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana (o que medir e onde coletar)
- **Contexto:** o roadmap pede medir uso de habilidades e distribuição de builds; não há serviço de métricas e o servidor Godot não expõe HTTP.
- **Opções consideradas:** (a) serviço externo (custo/dados); (b) endpoint HTTP no servidor Godot; (c) contadores em memória (`ServerMetrics`) emitidos como linha de log JSON a cada `--metrics-interval` (padrão 60 s) e no desligamento.
- **Escolha provisória:** (c). Só contagens agregadas por categoria/nome vindos de dados do jogo (`sanitize`, ≤512 chaves); sem id de personagem, nome, ticket ou segredo (testado). Categorias em `docs/E6_BALANCE.md`, seção 7.
- **Consequências:** coleta depende de quem recolhe o stdout do servidor; contadores zeram a cada reinício do processo (a linha final preserva o último valor). Persistência/agregação entre servidores e painel ficam para o E7.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0029 — Suíte de exploits/anti-duplicação como gate permanente
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Escolha provisória:** `backend/test/exploits.test.ts` (backend real, 20 testes) e `tests/e6_balance/test_exploits.gd` (servidor Godot, 14 verificações) tentam replay de recompensa, duplicação de uid, equipar+craftar+checkpoint simultâneos, replay/excesso de `talent_cmd`, descoberta repetida e checkpoint forjado; todos devem falhar a favor do jogo. Lacunas conhecidas em `docs/E6_BALANCE.md`, seção 8.
- **Consequências:** novas formas de recompensa/instância devem ganhar um cenário aqui. A unicidade global de `uid` entre personagens depende de só o servidor de sessão emitir instâncias (não de constraint no banco).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0030 — Endurecimento de rate limit sem infraestrutura externa
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** achados M1/M2/M3 do E4 (lockout dirigido, balde `unknown` compartilhado, `x-forwarded-for` forjável) e B4.
- **Opções consideradas:** (a) Redis/WAF agora (custo, credenciais); (b) manter como está; (c) corrigir o que o código pode: balde `(e-mail, IP)` antes do balde global, `TRUST_PROXY` obrigatório em production, IP só de cabeçalho configurado (`x-real-ip` por padrão; `x-forwarded-for` lido do fim com `TRUSTED_PROXY_HOPS`), limite de falhas em `/internal/*`.
- **Escolha provisória:** (c). Parte dependente de infra (WAF, limite compartilhado entre instâncias, proxy real) fica documentada como ABERTA em `docs/E4_SECURITY_REVIEW.md`.
- **Consequências:** botnet contra um e-mail ainda esgota o balde global (60); limites seguem por instância. Contrato HTTP compatível (apenas 429 antes/depois).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0031 — Chave por sessão (stateless) e orçamentos contra servidor comprometido
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** M5: segredo interno único; qualquer portador age sobre qualquer sessão e concede XP/stats sem teto.
- **Opções consideradas:** (a) segredo por servidor em tabela (exige gestão/rotação); (b) mTLS (infra); (c) chave derivada `HMAC(segredo, session_id)` sem estado, devolvida no registro e enviada em `X-Session-Key`; mais orçamento de XP por janela e teto relativo de stats.
- **Escolha provisória:** (c). `REQUIRE_SESSION_KEY` obrigatório em production; fora dele, desligável para compatibilidade com clientes antigos. Orçamento padrão 20 000 XP/60 s; teto de stat +10% do base por nível + folga fixa.
- **Consequências:** quem tem o segredo ainda pode registrar sessões novas; valores de orçamento/teto são heurísticos e podem bloquear jogo legítimo muito rápido (409/422) — calibrar com playtest.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0032 — Limite de conexões ENet por endereço no próprio servidor
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** M7: slots ociosos de uma só origem bloqueiam o servidor.
- **Escolha provisória:** `--max-conns-per-ip` (padrão 6), taxa de conexões novas 1/s com rajada 8, por `get_remote_address()`; rejeições contadas em `rejects.conn_limit`.
- **Consequências:** NAT/CGNAT e LANs de eventos compartilham IP (ajustar o limite). Não substitui firewall/anti-DDoS.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0033 — Build Windows por script reproduzível, features de exportação e id de build do commit
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** E7 pede build Windows reproduzível de cliente e servidor dedicado.
- **Escolha provisória:** `export_presets.cfg` com dois presets e features `eldervale_client`/`eldervale_server` (cena principal por feature em `project.godot`), `embed_pck=false`, `tools/build_windows.py` (templates 4.7.2 verificados por SHA-512 dentro de `.tools/`, zip determinístico, `MANIFEST.json`, `SHA256SUMS.txt`), versão em `BuildInfo.GAME_VERSION` e build id = hash do commit (+`-dirty`) em `build_info.json` gerado e descartado a cada build.
- **Consequências:** `.exe` não assinado e não executado no Windows nesta VM; um build anterior diferiu em PCK (causa não investigada).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0034 — Log estruturado, métricas operacionais e health sem serviço externo
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** diagnosticar alpha sem Datadog/Sentry e sem PII.
- **Escolha provisória:** backend: `X-Request-Id` (aceita o do cliente se válido), `GET /v1/ready` (503 com migrações pendentes), `GET /internal/metrics` (requireInternal; latência p50/p95, status, contadores, `players_online`). Godot: `ServerLog` com níveis, modo JSON e `scrub` (segredos, e-mail -> `[email]`, JWT), `ServerMetrics` com séries (`tick_ms`, `tick_dt_ms`, `snapshot_bytes`), gauges e contadores (`rejects`, `reconnects`, `disconnects`), arquivo de saúde atômico (`--health-file`). O cliente envia `X-Request-Id`.
- **Consequências:** coleta, rotação e retenção de logs continuam manuais; séries em memória (600 amostras).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0035 — Rascunhos legais e feedback manual na alpha
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão jurídica
- **Escolha provisória:** `docs/legal/` com rascunhos marcados "RASCUNHO — requer revisão jurídica" descrevendo só o que o software coleta (e-mail, hash de senha, personagem, logs, IP); `docs/FEEDBACK.md` com relato manual, sem coleta automática. Nenhum compromisso legal inventado; lacunas marcadas `[a definir]`.
- **Responsável/aprovação:** Proprietário do projeto; revisão jurídica pendente.

## DEC-0036 — Modelos 3D só no cliente: `visual_*` em dados, `ModelRig` e build sem assets no servidor
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** E8.1 troca as primitivas por GLB animados (KayKit/Quaternius, CC0) sem mudar autoridade do servidor nem protocolo.
- **Opções consideradas:** (a) cena `.tscn` por entidade com o GLB; (b) campos `visual_*` nos dados + um `ModelRig` genérico; (c) enviar a classe/modelo no snapshot.
- **Escolha provisória:** (b). `visual_scene` (alias do manifest, id ou `res://`), `visual_height` (o cliente mede o AABB e normaliza a escala), `visual_tint`, `visual_yaw_offset`, `visual_clips`, `visual_equip`, `visual_placeholder` em `EnemyData`, `data/classes/*.json` e `data/npcs/*.json`; validação no Godot e em `tools/visual_check.mjs` (confere clips/acessórios dentro do próprio `.glb`). `ModelRig` carrega sob demanda com cache de `PackedScene`, não carrega nada em headless/bot/teste e cai nas primitivas se faltar asset. O servidor exclui `assets/*` do `.pck`; o cliente exclui os pacotes ainda não usados. Nenhum campo novo de rede.
- **Consequências:** aliados remotos aparecem como Cavaleiro (o snapshot não traz a classe; corrigir exige campo aditivo no protocolo); chefe e bruto são o esqueleto guerreiro em escala maior com tintura (PLACEHOLDER); a lista de exclusão do cliente precisa ser mantida a cada pacote novo; `.exe` exportado não foi executado no Windows.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.


## DEC-0037 — Cenário 3D e iluminação só no cliente: `SceneryPlan` determinístico, MultiMesh sem colisão e presets de qualidade
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** E8.2 troca as primitivas dos cenários por arte nórdica e luz semi-realista sem tocar em servidor, protocolo ou física.
- **Opções consideradas:** (a) cenas `.tscn` por zona montadas à mão; (b) decoração gerada por um plano de dados, instanciada em `MultiMesh`; (c) decoração com colisão.
- **Escolha provisória:** (b), sem colisão (c fica fora do escopo). `SceneryTheme` (dados) + `SceneryPlan` (colocações por seed FNV-1a de `zona|sal`, filtro de câmera isométrica, exclusões) + `SceneryBuilder` (MultiMesh por asset/célula) + `SceneryEnv` (ambiente, sol ortogonal, humor por região, luzes). Objetos altos só no anel externo (e fora da sombra visual da câmera) para o jogador nunca sumir atrás de parede; paredes primitivas do lado da câmera viram barreiras baixas. Nada carrega em headless/bot/teste (`ModelRig.models_enabled()`). Presets Baixo/Médio/Alto em `QualitySettings` (padrão Médio; `--quality` > `user://settings.cfg` > padrão; F9 alterna); SSAO/SSIL/névoa volumétrica só em Forward+. Exportação: cliente passa a empacotar os 5 pacotes usados; servidor segue com `assets/*` excluído.
- **Consequências:** decoração atravessável; SSAO e névoa volumétrica não foram vistos (evidência em Compatibility/GL por software); medições de ms não valem para GPU real; sem menu de qualidade; `OcclusionFader` passou a validar instâncias liberadas; a exclusão de pacotes do cliente continua manual.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.


## DEC-0038 — VFX de combate só no cliente (catálogo em dados, CPUParticles3D, shaders premul) e classe dos aliados em `type = "player:<classe>"`
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** E8.3 precisa de efeitos de ataque, magia, projétil, impacto, telégrafo, morte, spawn, level up, loot, portal, cura e aura de chefe, sem tocar em servidor, física ou gameplay, e o E8.1 deixou aliados remotos sempre como Cavaleiro por falta de classe no snapshot.
- **Opções consideradas:** (a) cenas `.tscn` de efeito por habilidade; (b) catálogo JSON de camadas (`data/vfx/`) + `VfxPlayer` com pool; (c) `GPUParticles3D`; (d) para a classe: evento novo, campo novo no snapshot, ou sufixo no `type` existente.
- **Escolha provisória:** (b) com `CPUParticles3D` (confiável no Compatibility e em GL por software) e shaders espaciais próprios com `blend_premul_alpha` + uniform `cover` (legíveis sobre neve/pedra clara; aditivo só em orbes/riscos). Ligações habilidade/ataque/evento -> efeito em `data/vfx/bindings.json`, validadas no Godot (`VfxCatalog.validate`) e no Node (`tools/vfx_check.mjs`, dentro de `validate_content.mjs`, com cobertura obrigatória: toda habilidade e todo tipo de ataque de inimigo tem efeito). Pool por efeito, limite de efeitos simultâneos por prioridade, escala de densidade/luzes pelos presets Baixo/Médio/Alto. Headless/bot/teste não instancia nada (`VfxPlayer.enabled()` = `ModelRig.models_enabled()`). Projéteis são cosméticos (o snapshot não tem projéteis): o cliente simula uma trajetória reta com velocidade/alcance do `SkillData` e some no `EVENT_DAMAGE` da mesma origem. Conforto: tremor de câmera leve e hit-stop cosmético (só a animação do alvo, nunca `Engine.time_scale`), com `reduce_motion` (`--reduce-motion 1|0`, `[accessibility]` em `user://settings.cfg`) que desliga tremor, hit-stop e brilhos fortes. Classe: (d-sufixo) `type = "player:<class_id>"` — sem RPC/campo novo, sem mudança de codec (tabela de strings deduplica), kill-switch `--party-class 0`, cliente antigo ignora o sufixo.
- **Consequências:** a habilidade de um aliado remoto não é conhecida: ele mostra só o ataque básico da classe (o local infere pela borda de subida dos bits que enviou); o telégrafo de inimigo usa o `atk` já existente; os efeitos foram vistos só em Compatibility/GL por software (custo em GPU real e em Forward+ não medido); a animação dos modelos nas capturas tem sincronia aproximada com os efeitos; ataque básico/chuva de flechas do patrulheiro ficaram discretos; o cliente passa a empacotar os sprites Kenney de VFX (SFX seguem fora); servidor segue com `assets/*` excluído do `.pck`.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.



## DEC-0039 — Tema de UI nórdico só no cliente: `NorseTheme` em código, molduras procedurais, ícones game-icons por dados e efeitos que respeitam reduce-motion
- **Data:** 2026-11-02
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** E8.4 precisa de uma UI coerente (HUD, painéis, menus, login), com fontes, ícones, animações, créditos e opções, sem alterar gameplay, protocolo ou servidor, e corrigir a barra do "Alfa Espinhoso" que ficava na tela longe do chefe ou em outra zona.
- **Opções consideradas:** (a) `Theme` em `.tres` + texturas desenhadas à mão; (b) `Theme` montado em código (`NorseTheme.build()`), molduras 9-patch geradas por pixel (`UiArt`) e ícones mapeados em `data/ui/icons.json`; (c) para a barra do chefe: manter global, ou limitar por distância e zona; (d) para mana/stamina/XP: inventar valores no cliente, ou mostrar só o que o servidor envia.
- **Escolha provisória:** (b): um único tema (`UiStyle.theme()`) com variações de tipo (ModalPanel, HudPanel, Slot<Raridade>, ...), fontes Cinzel Decorative/Cinzel/IM Fell Double Pica/Noto Sans Runic com fallback e acentos do português; ícones SVG baixados do game-icons.net (CC BY 3.0) com o preto do fundo convertido em alfa no carregamento, mapeamento em dados validado por `tools/icons_check.mjs` (dentro de `validate_content.mjs`) e por `UiIcons.validate()`, e fallback de letra/primitiva; efeitos em `UiFx` (Tween) instantâneos em headless e reduzidos com `--reduce-motion`/opção. (c) a barra só aparece com chefe vivo na zona atual, a até 40 m (some a 46 m), com posição local conhecida, snapshot recente e sessão PLAYING; zerada na troca de zona. (d) só a vida é mostrada; as classes `StatBar` de mana/stamina/XP existem mas não são ligadas. Novas ações `options_toggle` (O) e `credits_toggle` (F1); Esc sem painel abre o Menu (o teste e5_ui "Esc sem painel não é consumido" foi trocado por "Esc sem painel abre o Menu"). O preset do cliente passa a excluir arquivo a arquivo os ícones/fontes NÃO usados (`tools/gen_export_filter.py`; o Godot dá prioridade ao exclude e a glob não tem classes de caracteres); o servidor continua com `assets/*` excluído.
- **Consequências:** a recarga da hotbar é uma ESTIMATIVA visual (começa na borda de subida da tecla com a recarga do `SkillData`; o servidor decide); sem barras de mana/stamina/XP até o protocolo enviá-las; ícones e molduras só vistos em Compatibility/GL por software; fontes IM Fell a 17 px são legíveis mas finas; a lista de exclusão do cliente precisa ser regenerada ao mapear um ícone novo (o teste `test_e84_export` falha se esquecer); ícones são decorativos e não substituem texto (acessibilidade por texto/tooltip mantida).
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0040 — Stack open source: usar o que o Godot embute (FastNoiseLite, meshoptimizer, Recast), adiar Terrain3D/Effekseer, não trocar a física sem decisão
- **Data:** 2026-12-15
- **Status:** PROPOSTA — aguarda revisão humana
- **Contexto:** o proprietário pediu para incorporar Jolt, Terrain3D, Effekseer, voxelized_geometry_tools, Recast, Material Maker, ozz-animation, meshoptimizer, FastNoiseLite, bgfx e Claude-Code-Game-Studios ao projeto e a projetos futuros.
- **Opções consideradas:** (a) vendorar cada biblioteca; (b) usar o que o Godot 4.7.2 já embute e avaliar plugins externos caso a caso; (c) adotar tudo, inclusive GDExtensions.
- **Escolha provisória:** (b). FastNoiseLite entra no cenário (só cliente); LOD/shadow mesh via importador (auditado, 128/128 ok); Recast só via NavigationServer3D (spike, E9); Terrain3D e Effekseer adiados (alteram arquitetura/VFX sem ganho medido; binários não obtidos nesta VM); ozz-animation, bgfx e voxelized_geometry_tools rejeitados para Godot; Claude-Code-Game-Studios entra só como referência de API e agentes reescritos (`docs/engine-reference/`, `docs/agents/`). Jolt: `project.godot` não alterado.
- **Consequências:** `--physics-engine` não existe no 4.7.2; Jolt só com a setting `physics/3d/physics_engine`. Com Jolt, e1–e5, happy e adventure passam igual e o microbench mostra 2x menos tempo por frame, mas a troca no servidor autoritativo exige aprovação. Detalhes e números em `docs/E8_OSS_STACK.md` e `docs/E8_NOISE_LOD.md`.
- **Responsável/aprovação:** Proprietário do projeto; aprovação pendente.

## DEC-0041 — Jolt Physics ativado em `project.godot` (servidor e cliente Godot)
- **Data:** 2026-12-17
- **Status:** APROVADA pelo proprietário (resposta "Sim, ativar" em 2026-12-17)
- **Contexto:** DEC-0040 mediu o Jolt sem ativá-lo (e1–e5, happy e adventure iguais ao padrão; microbench 1,43 ms/frame contra 2,97 do GodotPhysics).
- **Escolha:** `[physics] 3d/physics_engine="Jolt Physics"`. Cliente e servidor Godot devem usar o mesmo motor (o projeto compartilha `project.godot`). Sonda: `physics_engine == "Jolt Physics"` e `ClassDB.class_exists("JoltPhysicsServer3D") == true`.
- **Verificado após a troca (Godot 4.7.2 headless):** e1 34, e2 357, e3 334, e4 258, e5_world 210, e6_classes 693, e8_scenery 252, e8_vfx 329, todos 0 falhas. Não verificado: jogo no Windows com a troca.
- **Rollback:** remover a seção `[physics]` de `project.godot`.

## DEC-0042 — Início da migração para motor nativo C++ (bgfx, Jolt, Recast/Detour, ozz, meshoptimizer, FastNoiseLite): fatia vertical 0 em `native/`
- **Data:** 2026-12-17
- **Status:** **APPROVED** (migração C++ aprovada pelo proprietário em 2026-12-17; resposta "Trocar de engine: reescrever em C++" e aprovação posterior). Plano e fases em `docs/NATIVE_MIGRATION_PLAN.md`; o cronograma continua sendo estimativa, não promessa. O Godot permanece o jogo jogável até a paridade ser provada.
- **Contexto:** o proprietário pediu migração total do Eldervale (hoje Godot 4.7.2, servidor autoritativo, 20+ suítes de teste) para as ferramentas da lista DEC-0040, com Claude-Code-Game-Studios como método. DEC-0040 tinha recomendado não trocar de engine; o proprietário decidiu trocar.
- **Opções consideradas:** (a) manter Godot e usar as bibliotecas embutidas (DEC-0040); (b) migração total imediata; (c) fatia vertical nativa mantendo o Godot jogável e decidir por evidência.
- **Escolha:** (c) como primeira etapa da decisão do proprietário: `native/` (CMake, C++20, `FetchContent` com tags fixas) sem tocar no Godot. Fatia 0 entregue: terreno FastNoiseLite+meshoptimizer, física Jolt a 20 Hz, navegação Recast/Detour, animação ozz a partir de glTF, render bgfx, câmera isométrica igual à do Godot, dados lidos de `data/` sem cópia, 6 testes ctest.
- **Verificado (Linux, sem GPU):** `ctest` 6/6; screenshot via Xvfb+llvmpipe (OpenGL 4.3 com shim EGL→GLX só de teste, pois a VM não tem libEGL); Godot intacto: `validate_content` 0 erros, e1 34, e2 357, e3 334, e4 258, e8_scenery 252, todos 0 falhas. **Não verificado:** Windows/MSVC, GLFW, GPU real, D3D11/Vulkan (shaderc desligado; shaders GLSL embutidos).
- **Consequências:** estimativa de paridade 62–102 semanas-pessoa (`docs/NATIVE_MIGRATION_PLAN.md`); rede/servidor/combate/UI/VFX/conteúdo ainda não existem no nativo; personagens "realistas sombrios" **não** têm fonte CC0 pronta (lacuna documentada no plano §5) — decisão de arte pendente. Dependências permissivas (MIT/BSD/zlib), versões em `native/THIRD_PARTY.md`.
- **Rollback:** remover `native/` e este registro; nenhum arquivo do Godot foi alterado.
- **Responsável/aprovação:** Proprietário do projeto (aprovada em 2026-12-17).
- **Atualização 2026-12-17 (Fase 2):** rede ENet com protocolo v2 e pipeline offline de personagens entregues em `native/` (ver plano §3.2); ENet `v1.3.18` (MIT) adicionado a `native/THIRD_PARTY.md`.

## DEC-0043 — Arte realista: MakeHuman (dados CC0) + Blender/bpy por script; migração nativa C++ aprovada
- **Data:** 2026-12-17
- **Status:** APROVADA pelo proprietário (respostas "MakeHuman + Blender" e "migração completa C++" em 2026-12-17); resultado visual ainda PROTÓTIPO
- **Contexto:** DEC-0042 deixou a fonte de arte realista em aberto; o proprietário escolheu MakeHuman + Blender e a migração completa para C++ (bgfx, Jolt, Recast, ozz, meshoptimizer, FastNoiseLite).
- **Escolha:** `tools/art/` gera GLBs riggados (esqueleto `game_engine`, 53 juntas) a partir de dados CC0 do MPFB2 (commit 232321450cb8f1090efb30dd70465c6749dc94d6), com roupas/cabelo/texturas procedurais e 22 clipes retargetados do KayKit (CC0). Código GPL/AGPL do MakeHuman/MPFB2 não é usado nem copiado. Ver `docs/ART_PIPELINE.md` e `docs/ASSET_CREDITS.md`.
- **Consequências:** 3 personagens (warrior/mage/ranger), 49–55 mil triângulos cada, sem LOD; qualidade de protótipo (mago com saia em sino, ranger com roupa colada, cabelo/barba blocados). Não carregados ainda no Godot nem no `native/`. `makehuman-assets` (roupas/cabelo) não é clonável: precisa de download manual no Windows ou peças modeladas no Blender.
- **Responsável/aprovação:** Proprietário do projeto.

## DEC-0044 — Arte realista v2: pecas Quaternius (CC0) + cabeca/maos MakeHuman, esqueleto Quaternius com os 53 nomes do contrato; Bestiary (QAL) so local
- **Data:** 2026-12-17
- **Status:** PROPOSTA (aguarda aprovacao do proprietario); substitui a parte de roupas procedurais de DEC-0043 se aprovada
- **Contexto:** o proprietario forneceu `Modular Character Outfits - Fantasy` (CC0) e `Bestiary - Dungeon Monsters Kit` (QAL). Inspecao dos rigs: ambos usam esqueleto estilo UE em T-pose com os mesmos nomes do `game_engine` (+ `root`, `Head` e juntas `*_leaf`); 65 juntas = 53 + 12 folhas. O pacote Outfits nao tem cabeca/maos/corpo base (so roupas).
- **Opcoes consideradas:** (a) esqueleto/malhas Quaternius + cabeca/antebracos/maos MakeHuman deformados para o espaco Quaternius, mesmas animacoes por retarget; (b) manter corpo MakeHuman e transferir pesos das roupas Quaternius; (c) manter v1 100% procedural.
- **Escolha:** (a). Esqueleto final = Quaternius renomeado (`Head`->`head`, `root`->`Root`, folhas removidas) = os 53 nomes ja usados (contrato de DEC-0043 preservado); pecas recoloridas por regiao UV (dessaturado/sombrio), LOD0 (<25 mil tris) e `_lod1.glb` por meshoptimizer; 22 clipes KayKit via `retarget.py` sem alteracao. Monstros: `tools/art/import_bestiary.py` gera `imp_anim.glb`/`puglin_anim.glb` locais (mesmo retarget), nunca versionados.
- **Verificado:** `tools/art/check_all.sh` APROVADO (6 GLB); warrior 18.790 / mage 18.194 / ranger 21.908 tris no LOD0, 8.502 / 8.258 / 12.556 no LOD1; 22 clipes; previews Cycles inspecionados. Tamanho versionado novo: ~11 MB de pecas CC0 + ~10 MB de GLB (substituem ~12 MB dos GLB v1). **Nao verificado:** carga no Godot/`native/`, desempenho, troca de LOD em runtime.
- **Consequencias:** qualidade visual sobe nas roupas, mas rosto/cabelo MakeHuman continuam prototipo e guerreiro/mago compartilham a mesma silhueta (so ha Peasant/Ranger Male no pacote gratuito). O Bestiary (QAL, proibe redistribuir como asset) nao pode ser commitado; usar no jogo exportado exige confirmacao do proprietario da leitura da QAL.
- **Rollback:** `git revert` do commit (restaura os GLB v1); remover `assets/third_party/quaternius_outfits_fantasy/`, `tools/art/{build_quaternius,quaternius,import_bestiary}.py`, o bloco `quaternius` de `data/art/characters/*.json` e a entrada em `tools/build_asset_manifest.py`.
- **Responsavel/aprovacao:** Proprietario do projeto; aprovacao pendente.

# Agentes de revisao do Eldervale (modelos)

Definicoes de subagentes do Claude Code adaptadas de [Claude-Code-Game-Studios](https://github.com/Donchitos/Claude-Code-Game-Studios)
(MIT, (c) 2026 Donchitos) e reescritas para as regras do Eldervale (`AGENTS.md`), sem o protocolo de "pedir aprovacao antes de cada escrita",
que travaria execucoes autonomas.

Todos sao somente leitura (Read/Glob/Grep/Bash). Para ativa-los no Claude Code, copie os `.md` desta pasta para `.claude/agents/`
(o Claude nao grava em `.claude/` pelo dispositivo remoto; copie manualmente ou peca na sua maquina):

    mkdir -p .claude/agents && cp docs/agents/godot-*.md .claude/agents/

- `godot-gdscript-reviewer`: GDScript, API 4.7, autoridade do servidor.
- `godot-vfx-tech-artist`: shaders, VFX, iluminacao, orcamento de render.
- `godot-perf-analyst`: tick, banda, draw calls (medir antes de opinar).
- `godot-netcode-reviewer`: ENet, protocolo aditivo, sessoes, segredos.

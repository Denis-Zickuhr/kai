---
name: lanca-versao
description: Fluxo de release do Kai (auditoria, commits, PR, testes e o comando Publish release). Use quando o usuário disser "lança versão <Tag>" (ex.: "lança versão beta.4").
---

# Lançar versão `<Tag>`

Só parar por bloqueio externo real (credencial, autorização, decisão do usuário), explicando objetivamente.

## Convenções do repo

- Beta: tag `v<core>-beta.N`; estável: tag `vX.Y.Z`. Ambas a partir do `main`.
  `<core>` vem de `project(kai VERSION x.y.z ...)` no `CMakeLists.txt`.
  Se o usuário disser só `beta.4`, a tag é `v<core>-beta.4`.
- Não há CI. Quem publica é o dono, pelo comando **Publish release** do `kai.yml`
  (`packaging/release.py`, um programa KIP): builda `origin/main` ou `origin/beta` em
  Docker, assina o `SHA256SUMS` e cria a release. O agente não cria tag nem release
  por fora dele.
- Commits/PRs: sem `Co-Authored-By`, sem "Generated with" (AGENTS.md §11).
  Autor = `git config user.name/user.email`.
- Não rodar cmake/ctest/docker localmente sem o usuário pedir: ele controla o
  container de build.

## Passos

1. **Auditoria**: `git status`, branches, `git log origin/main..HEAD`, PRs
   abertos (`gh pr list`). Ver untracked sem lixo/segredos. Nunca commitar
   `build*/`, `dist/`, `.claude/worktrees`.
2. **Commits**: agrupar por assunto, mensagens claras (conventional commits).
3. **Testes**: pedir ao usuário a suíte completa (`kai test all`) e só seguir com
   ela verde. Corrigir a causa raiz; nunca desabilitar/pular teste.
4. **PR** da branch de trabalho para `main` e merge (sem force push, sem reescrever
   histórico). `git fetch` e conferir que `origin/main` é o commit validado.
5. **Notas**: redigir em inglês o que a versão traz, por feature, para o usuário
   colar no campo de notas.
6. **Publicar**: o usuário roda **Publish release** (tag, árvore, assets,
   sobrescrever ou não). Depois conferir `gh release view <tag>` com os artefatos,
   `SHA256SUMS` e `SHA256SUMS.sig`.
7. **Relatório final**: commits, PRs, resultado dos testes, tag + commit, status da
   release. Sem alegar sucesso sem evidência.

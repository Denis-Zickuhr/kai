# Análise técnica — Provedores (login em nuvem) no Kai

> Documento de análise, escrito **antes** da implementação (2026-12-07), sobre o branch
> `feat/terminal-reply-actions` (`f7b8e4c`), que tinha 22 arquivos sem commit. Comece num branch novo depois que
> aquele trabalho entrar. Leia antes: `AGENTS.md`, `docs/philosophy.md`, `docs/privacy.md`, `specs/12-ai-assistant.md`,
> `docs/terminal-targets-wsl.md`. Linhas citadas valem para esse estado do código: confira antes de editar.

## 1. Pedido

Uma tela nova, **Provedores**: cadastrar provedores de autenticação (AWS, Azure, Google Cloud), o Kai controlar o
login, escolher qual está ativo e com quais configurações (perfil, usuário etc.), "autologin" com notificação quando
exigir ação, e o MCP saber usar. Genérico para vários provedores. **Foco em segurança e em não vazar dados.**
Na tela, entra no menu **Exibir**, junto de **Variáveis** (um painel).

### Decisões do usuário (2026-12-07)

| Tema | Decisão |
|---|---|
| Login AWS | **SSO** (`aws sso login`, IAM Identity Center). Usado em outro PC, não no de desenvolvimento. |
| Ambiente | **Kai no Windows, CLI no WSL.** Cada conexão aponta para um **alvo de terminal**. |
| Autologin | Renovar em silêncio quando a CLI permitir; se precisar da pessoa, **só notificar**; o clique abre o login. Não abre navegador sozinho. |
| Alcance | Um ativo global **por nuvem**, com troca **por pasta**. Vale só dentro do Kai; não altera os arquivos de configuração da nuvem. |

### Suposições (não foram perguntadas; confirmar se pesarem)

- AWS é a primeira entrega completa; Azure e GCP usam a mesma interface e vêm depois.
- Nome na interface: "Provedores". No código: `Cloud*` e chaves i18n `cloud.*`, para não colidir com os provedores
  de IA e da Store.
- Sem verbos novos na CLI `kai` na v1 (ver §3, regra 6).

## 2. Filosofia

Cabe no Kai com duas condições, e **`docs/philosophy.md` e `docs/privacy.md` mudam no mesmo commit**:

- Princípio 7 ("não age nem acessa a rede sozinho"): a verificação periódica de sessão é **opt-in por conexão,
  desligada por padrão**. Sem nenhuma conexão cadastrada não há processo, timer, chip nem rede.
- Princípio 1 ("a janela nunca abre sozinha"): notificação e login não mostram a janela principal.
- Sem dependência nova: o Kai **orquestra a CLI oficial** (`aws`, `az`, `gcloud`). Nada de SDK nem OAuth próprio.

## 3. Segurança — invariantes (cada um com teste)

1. **O Kai nunca lê, guarda, copia, exibe nem trafega credencial.** Os tokens ficam no cache da própria CLI.
   - Não abrir `~/.aws/sso/cache`, `~/.aws/credentials`, caches do `~/.azure` nem do `~/.config/gcloud`.
   - Proibidos: `aws configure export-credentials`, `aws configure get` de chave secreta, `aws sso get-role-credentials`,
     qualquer `--debug`, `az account get-access-token` sem `--query expiresOn`, `gcloud auth print-access-token` sem
     descartar a saída **dentro** do shell.
2. **Só seletores não secretos entram no ambiente dos comandos** (nome de perfil, região, nome de configuração).
   Motivo concreto: com alvo de terminal o ambiente vai **no texto do comando** (`posixEnvExports`), que aparece na
   lista de processos e no log (ver §10).
3. **Argumentos fixos.** Nomes de perfil, região etc. vêm de arquivos que o Kai não controla: validar com lista
   branca (ex.: `^[A-Za-z0-9_.@:/+=-]{1,128}$`, sem começar com `-`) e sempre citar. Nada de texto livre na linha.
4. **A saída do login é sensível** (URL de autorização, código de dispositivo): fica só em memória, não vai para
   Logger, painel de Saída, histórico, notificação, conversa de IA nem MCP. Mensagem de erro mostrada é um texto do
   Kai mais, no máximo, a última linha de `stderr` com URLs e tokens removidos.
5. **URL aberta pelo Kai só se for `https` e de host conhecido** (`*.amazonaws.com`, `*.awsapps.com`,
   `signin.aws.amazon.com`, `login.microsoftonline.com`, `microsoft.com`, `accounts.google.com`, partições `.cn` se
   necessário). Host fora da lista: mostrar o endereço e pedir confirmação.
6. **Login, logout, troca de ativo e cadastro nunca pelo socket IPC público** (qualquer script rodado pelo Kai fala
   com ele, sem autenticação). Só pela UI e pelo MCP autenticado com aprovação. Comando, hook, agendamento, `kai.yml`,
   pacote da Store e importação **não** criam conexão, não fixam pasta e não disparam login.
7. **Nada disso é exportado ou sincronizado.** Arquivo próprio, local, `0600`.
8. ID de conta, ARN, e-mail e tenant são dados pessoais: não vão para o log; são mascarados para a IA/MCP quando
   "esconder segredos" está ligado (padrão no MCP).
9. Logout sempre pede confirmação. Atenção: `aws sso logout` encerra **todas** as sessões SSO daquela máquina, não só
   a do perfil; o texto de confirmação precisa dizer isso.

## 4. Modelo e armazenamento

`providers.json` na pasta de configuração (`QSaveFile`, `0600`, `readJsonWithRecovery`; corrompido = recupera, nunca
quebra):

```jsonc
{
  "connections": [{
    "id": "…", "name": "Trabalho dev", "kind": "aws",      // aws | azure | gcp
    "target": "WSL",                                       // alvo de terminal onde a CLI vive; "" = local
    "profile": "dev",                                      // perfil AWS / configuração gcloud
    "region": "",                                          // vazio = o do perfil
    "subscription": "", "project": "",                     // azure / gcp
    "autoRenew": false, "checkMinutes": 15                 // mínimo 5
  }],
  "active":  { "aws": "<id>" },
  "folders": { "<folderId>": { "aws": "<id>|none" } }      // ausente = herda
}
```

- O vínculo por pasta fica **aqui**, não em `Folder`: assim nunca entra em export, bundle ou sync. Verificar se o
  sync de projeto preserva o `folderId`; se não preservar, guardar também o caminho da pasta.
- Resolução: pasta do comando → pais → ativo global → nenhum. `none` interrompe a herança.
- Alvo padrão de uma conexão nova: o alvo de terminal padrão do Kai (no Windows, WSL).
- Perfis são **da CLI**: o Kai lista os existentes; "Novo perfil" abre `aws configure sso` num terminal interativo no
  alvo (quem grava o arquivo é a CLI). O Kai não edita `~/.aws/config`.

## 5. Arquitetura (camadas do AGENTS.md §1)

| Camada | Arquivos | Papel |
|---|---|---|
| `core/` | `cloud-connection.{h,cpp}` | modelo, JSON, resolução pasta→global, validação de nomes, variáveis por conexão (puro) |
| `engine/cloud/` | `cloud-adapter.h`, `aws-adapter`, `azure-adapter`, `gcp-adapter` | só montam argumentos e interpretam saída (puros, testáveis) |
| `engine/cloud/` | `cloud-cli-runner`, `cloud-session-manager` | `QProcess` assíncrono pelo alvo, timeout, cancelar; estados, timer, sinais |
| `ui/features/providers/` | painel, diálogo de edição, diálogo de login | só sinais/slots com o manager |

Interface do adaptador: `listProfiles`, `describe(profile)` (campos não secretos), `checkStatus`, `login`, `logout`,
`environmentFor(connection)`.

**Executar pelo alvo de terminal:** reaproveitar a montagem de `applyTerminalProfile`
(`execution-pipeline-command.cpp`), extraindo-a para um helper, em vez de duplicar o escape.

- Não usar o caminho de execução de comandos (histórico, painel, processos): é um `QProcess` próprio, sem log de saída.
- O alvo WSL padrão usa `bash -lic`, e o `.bashrc` pode imprimir ruído: delimitar a saída com sentinelas (como na
  captura de env) antes de interpretar o JSON.
- Cada chamada tem timeout; cancelar o login mata o processo **dentro** do WSL também (ver `setRemoteKillCommandLine`).
  Sair do Kai não deixa login órfão (princípio 4).

## 6. Adaptadores

> Os comandos abaixo vêm do conhecimento das CLIs, não foram executados com uma conta real. **Conferir na
> documentação oficial e na versão instalada antes de fixar o parser.** No PC de desenvolvimento há só `aws` 2.37.9,
> sem perfil configurado.

**AWS (v1)**
- Perfis: `aws configure list-profiles`. Detalhes: `aws configure get <chave> --profile P` para `sso_session`,
  `sso_start_url`, `sso_account_id`, `sso_role_name`, `region`.
- Estado: `aws sts get-caller-identity --profile P --output json` (conta, ARN, usuário).
- Login: `aws sso login --profile P --no-browser`; o Kai captura a URL, valida (§3.5) e abre no navegador do
  Windows. O retorno do fluxo padrão é em `127.0.0.1` dentro do WSL, que em geral o WSL2 encaminha; se falhar,
  oferecer `--use-device-code` e mostrar o código no diálogo.
- Renovação silenciosa: só com perfil no formato `sso-session` (a própria CLI renova ao ser usada). No formato
  antigo, avisar na tela que não renova.
- Variáveis: `AWS_PROFILE`; `AWS_REGION` e `AWS_DEFAULT_REGION` só se a conexão fixar região.
- `AWS_ACCESS_KEY_ID`/`AWS_SECRET_ACCESS_KEY` já presentes no alvo **vencem o perfil**: detectar a presença (nunca o
  valor) e avisar no painel.
- Validade restante: a v1 mostra "ativa, verificada há X", sem contagem regressiva (obter a data exigiria ler
  credenciais ou cache).

**Azure (v2)**
- A troca de assinatura do `az` é estado global. Para não afetar o terminal de fora: cada conexão usa um
  `AZURE_CONFIG_DIR` próprio do Kai no alvo (diretório `0700`, login separado), e `az account set` roda dentro dele.
- `az login` (ou `--use-device-code`), `az account list -o json`, estado e validade por
  `az account get-access-token --query expiresOn -o tsv`.
- Variáveis: `AZURE_CONFIG_DIR`, `AZURE_SUBSCRIPTION_ID`.

**Google Cloud (v2)**
- `gcloud config configurations list --format=json`; seleção por processo com `CLOUDSDK_ACTIVE_CONFIG_NAME`, projeto
  com `CLOUDSDK_CORE_PROJECT`.
- Login `gcloud auth login --no-launch-browser` pede um código colado de volta: o diálogo precisa de campo de entrada
  (oculto, nunca guardado). Estado pelo código de saída de `gcloud auth print-access-token >/dev/null`.
- Credenciais de aplicação (`application-default login`) são um login separado, usado pelos SDKs: opção da conexão.

## 7. Comportamento

### Estados
`Desconhecido → Verificando → Ativa | Precisa de login | Erro` e `Entrando`. Erro separa **CLI não encontrada**,
**alvo indisponível** e **sem rede**: sem rede não é sessão expirada e não notifica.

### Autologin
- Com `autoRenew` ligado, verificar no intervalo apenas conexões em uso (ativa global ou fixada em pasta). Desligado:
  só verifica ao abrir o painel ou clicar em "Verificar".
- Notificar **uma vez** na passagem de Ativa para Precisa de login; clique inicia o login. Respeitar o interruptor
  geral de notificações, com um interruptor próprio do evento, e registrar no histórico (sem URL nem conta).
- Hoje `messageClicked` (`main-window-shell.cpp:126`) só trata captura de tela: generalizar para "ação da última
  notificação", limpando-a quando outra notificação aparece, para o clique nunca disparar a ação errada. Onde o
  desktop não entrega o clique, painel e linha de status bastam.
- **WSL:** chamar `wsl.exe` periodicamente acorda e mantém a VM. Antes de uma verificação automática, pular se a
  distro não estiver rodando (`wsl.exe -l --running`).

### Injeção nos comandos
- Acrescentar `applyCloudBuiltins` ao lado de `applyProjectBuiltins` (`execution-pipeline-command.cpp:215`; chamado
  também em `execution-pipeline-run.cpp:90` e `execution-pipeline-command.cpp:248`), usando `setBuiltinVar`: é a
  precedência **mais baixa**, então variável do usuário com o mesmo nome vence. **Limpar** as variáveis quando não há
  conexão, para não herdar a da execução anterior.
- Testar todos os caminhos: comando shell e linguagens, KIP, hooks pre/post/cleanup, condições, pipelines,
  agendados, segundo plano, e a CLI local (`cli-local-executor.cpp`, que monta o próprio `ExecutionPipeline` e precisa
  receber a configuração).
- Se o alvo efetivo do comando for diferente do alvo da conexão, injetar e avisar uma linha na saída (o cache de
  login pode não existir lá).
- Sessão conhecida como expirada não bloqueia a execução: avisar na saída, com a ação "Entrar".
- HTTP: sem assinatura SigV4 nesta feature.

## 8. Interface

- Painel `providers`, registrado como o de Variáveis (`main-window-layout.cpp:572`, id em `layout-model.h:59`),
  aparece em Exibir. Lista no padrão do AGENTS.md §10 com `+ Adicionar` e `RowEditDialog`; cada linha precisa a mais
  de um ponto de estado, "usar" e "entrar/sair". É uma extensão do padrão: **mostrar um print ao usuário antes de
  fechar o desenho**.
- Diálogo de login: estado, "Abrir navegador", código (se houver), "Cancelar".
- Editor de pasta: um seletor por nuvem (`Herdar` / `Nenhum` / conexões), só se existir conexão.
- Linha de status: chip com a conexão ativa e o estado (para ninguém rodar na conta errada sem ver). Bandeja:
  submenu para trocar a ativa e entrar.
- AGENTS.md §8 (i18n en+pt), §9 (cantos, conferir os três), §10 (texto curto, fundo transparente).
- Ajuda no app, `docs/providers.md`, `sample/providers/` com uma CLI falsa para testar sem conta.

## 9. MCP / assistente ("ensinar o MCP")

Em `AgentToolbox`, com métodos novos em `AgentToolHost` (padrão "não suportado"):

| Ferramenta | Risco | Devolve |
|---|---|---|
| `kai_provider_list` | Read | nome, nuvem, estado, ativa, perfil, região (conta/usuário mascarados) |
| `kai_provider_save` | Write | cria/edita conexão (sem segredo algum no esquema) |
| `kai_provider_use` | Write | troca a ativa ou fixa numa pasta |
| `kai_provider_login` / `_logout` | Danger | só o estado final; **nunca** URL, código ou saída da CLI |

- Novo guia `providers` em `assets/manifesto/` (como `store` e `screenshot`) e menção nas instruções do servidor MCP.
- O cartão de aprovação de **rodar comando** mostra a conexão que será usada: com ela ativa, o agente age na nuvem
  de verdade.
- Risco que sobra e vai para `docs/providers.md`: um comando aprovado pode imprimir credenciais, e a saída vai para
  a IA. A proteção é a aprovação.

## 10. Vazamento que já existe (corrigir primeiro)

Achado por leitura do código, **não reproduzido**: `ProcessRunner::start` registra
`maskSecretsForLog(command)` (`process-runner.cpp`, ~linha 650), mas a máscara só reconhece `export NOME='…'` em
texto puro. Num alvo com `{{command_b64}}` (o WSL padrão) os `export` estão em base64, então **variáveis secretas vão
para o log do Kai, apenas codificadas**, e ficam visíveis na linha de comando do processo.

Correção, em commit separado e com teste que falhe no código atual: logar o comando antes do encapsulamento (ou
omitir o argumento base64). Considerar também passar o ambiente por arquivo temporário (`ScriptSpill`, hoje usado só
quando a linha estoura o limite) quando houver variável secreta, conferindo permissão e remoção do arquivo.

Relacionado, menor: `dynamic-vars.json` é gravado sem `0600`, e pode guardar variáveis secretas persistidas.

## 11. Fases

0. Correção do §10.
1. Modelo, armazenamento, adaptador AWS, painel, estado, login/logout.
2. Injeção nos comandos, vínculo por pasta, linha de status e bandeja.
3. Autologin e notificação.
4. MCP, manifesto, documentação, filosofia e privacidade.
5. Azure e Google Cloud.

Cada fase compila sem avisos, vem com testes e com o checklist manual do AGENTS.md §7.

## 12. Testes

Nenhuma chamada real de nuvem: CLI falsa (script) e saídas gravadas. Rodar só os testes relevantes, offscreen.

- Parsers e argumentos de cada adaptador; nomes maliciosos (`; rm`, `$(…)`, `-flag`, quebra de linha) recusados.
- Log, histórico, notificações e conversa de IA não contêm URL, código, token nem ID de conta após um login falso.
- Nenhum formato de export/sync/bundle contém `providers.json` (como `noExportOrSettingsFileEverContainsTheKey`).
- Arquivo `0600`; JSON corrompido é recuperado.
- Resolução pasta → global → `none`; variável do usuário vence; nada sobra da execução anterior.
- IPC público não tem verbo de provedor; MCP exige aprovação para escrever e logar.
- Uma notificação por expiração; sem rede não notifica; nada roda sem conexão cadastrada.

## 13. Validar no PC com SSO

- [ ] `aws sso login --no-browser` pelo Kai no Windows: a URL é capturada, abre no navegador e o retorno chega ao WSL.
- [ ] O fallback com código de dispositivo funciona.
- [ ] Renovação silenciosa depois de algumas horas, com perfil `sso-session`.
- [ ] Um comando no alvo WSL enxerga o `AWS_PROFILE` escolhido, mesmo que o `.bashrc` exporte outro.
- [ ] Com a distro WSL desligada, a verificação automática não a acorda.

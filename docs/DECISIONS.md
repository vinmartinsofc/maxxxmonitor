# Decisões técnicas

## Linguagem: C++20 com API nativa do Windows (Win32)
Executável leve, sem dependências para rodar e acesso direto às APIs do sistema.

## Build: CMake + Visual Studio (2022 ou 2026)
Padrão do mercado em C++. Os comandos estão detalhados em BUILD.md.

## Exibição na taskbar: janela sem borda, sempre no topo, encaixada sobre a taskbar
O Windows 11 não tem mais API oficial para widgets dentro da taskbar. A abordagem escolhida cobre os quatro lados da taskbar e a escolha de lado (esquerdo/direito).

Detalhes da implementação (etapa 2):
- Posição e lado da taskbar vêm de `SHAppBarMessage(ABM_GETTASKBARPOS)`.
- A área do relógio/bandeja é a janela filha `TrayNotifyWnd`; o MyBar fica ao lado dela, nunca em cima.
- Estilos da janela: `WS_POPUP` + `WS_EX_TOOLWINDOW` (sem botão na taskbar/Alt+Tab) + `WS_EX_TOPMOST` + `WS_EX_NOACTIVATE` (não rouba o foco).
- Como a taskbar também é "sempre no topo", um timer de 1 s reaplica posição e `HWND_TOPMOST`. Também reposicionamos em `WM_DISPLAYCHANGE`, `WM_DPICHANGED`, `WM_SETTINGCHANGE` e na mensagem `TaskbarCreated` (Explorer reiniciou).
- O processo declara DPI "per-monitor v2" para que as medidas da taskbar venham em pixels reais.
- Saída do programa: menu de clique direito com "Sair" (não há janela comum nem botão na taskbar).
- Limitações atuais: só o monitor principal; taskbar em modo ocultar automaticamente não foi tratada; modos topo/esquerda/direita implementados mas ainda não testados (Windows 11 só oferece a taskbar embaixo).

## Fontes de dados (implementado na etapa 3, em `system_stats.cpp`)
- **CPU:** PDH, contador `\Processor Information(_Total)\% Processor Utility` (o mesmo critério do Gerenciador de Tarefas). Usamos `PdhAddEnglishCounter`, que funciona em qualquer idioma do Windows. Plano B se o contador não existir: `\Processor(_Total)\% Processor Time` e, em último caso, `GetSystemTimes`. O valor é limitado a 100%.
- **RAM:** `GlobalMemoryStatusEx` (usada = total físico − disponível).
- **Rede:** `GetIfTable2` (IP Helper). A cada segundo calcula a diferença dos contadores de bytes de cada adaptador e converte para kilobits por segundo (bytes × 8 / 1000 / segundos).
  - Só entram adaptadores ativos, que não sejam loopback e que sejam de hardware (flag `HardwareInterface`). Isso evita contar duas vezes o tráfego de adaptadores virtuais (VirtualBox, Hyper-V, VPN).
  - Um adaptador que acabou de aparecer não entra na primeira leitura, para não gerar um pico falso.
- Atualização por timer de 1 s; a tela é redesenhada com buffer em memória, para não piscar.

## Abordagem escolhida: janela sobre a taskbar (caminho A) e não ícones de bandeja
O Compact Tray Meter, referência do projeto, usa ícones na área de notificação (nativos do Windows: posição, transparência, tema e tooltip vêm de graça), mas isso limita o layout (ícone de 16×16 px, poucos dígitos), não permite escolher o lado e o Windows 11 pode esconder o ícone no menu "^". Para atender à especificação (ícone + número, escolha de lado, quatro posições da taskbar), mantemos a janela. Um modo alternativo de ícones de bandeja pode ser considerado no futuro.

## Temperatura da CPU: adiada
O Windows não expõe esse dado de forma confiável sem driver de terceiros e privilégio de administrador. Decisão do projeto: deixar para depois das demais funcionalidades.

## Inicialização com o Windows (planejado)
Chave de registro `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, com opção de ativar/desativar.

## Regras do projeto
1. Antes de implementar código, resumir as ações e aguardar confirmação.
2. Preferência por C++.
3. Documentação sempre atualizada junto com as implementações.
4. Só o necessário vai para o GitHub; o resto no `.gitignore`.
5. O usuário final conhece apenas Java: tudo que precisa ser executado deve estar descrito passo a passo.

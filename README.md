# MyBar

Monitor de recursos do sistema em tempo real, fixado na barra de tarefas (taskbar) do Windows.
Inspirado na extensão System Monitor do GNOME e no Compact Tray Meter.

## Funcionalidades planejadas

- CPU (%), memória RAM (%) e rede (upload/download em Kb/s), com ícones descritivos
- Design minimalista, com cores que se adaptam aos temas claro e escuro
- Posição à esquerda ou à direita, com a taskbar em qualquer lado (topo, baixo, esquerda, direita)
- Tooltip com detalhes ao passar o mouse
- Iniciar com o Windows (opcional, ativa/desativa)
- Temperatura da CPU: adiada para uma etapa futura

## Status

Etapa 3 concluída: CPU, RAM e rede reais, atualizados a cada segundo (visual ainda provisório).
Veja [docs/PROGRESS.md](docs/PROGRESS.md).

## Como compilar e executar

Passo a passo em [docs/BUILD.md](docs/BUILD.md).

## Documentação

- [docs/BUILD.md](docs/BUILD.md): como compilar, executar e fechar
- [docs/DECISIONS.md](docs/DECISIONS.md): decisões técnicas e motivos
- [docs/PROGRESS.md](docs/PROGRESS.md): etapas concluídas e próximas

## Estrutura do código

- `src/main.cpp`: ponto de entrada; define o lado da taskbar (`kBarSide`)
- `src/taskbar.h/.cpp`: descobre posição e tamanho da taskbar
- `src/system_stats.h/.cpp`: lê CPU, RAM e rede
- `src/bar_window.h/.cpp`: a janela do MyBar (posição, desenho, menu "Sair")

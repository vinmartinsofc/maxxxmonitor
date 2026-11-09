# Progresso

## Concluído
- [x] Etapa 1: estrutura do repositório, `.gitignore`, `CMakeLists.txt`, README e guia de build. Testada: compila e roda (Visual Studio 2026).
- [x] Etapa 2: janela encaixada na taskbar (embaixo, lado direito). Testada: funciona.
- [x] Etapa 3: CPU, RAM e rede reais, atualizados a cada segundo, mostrados em duas linhas de texto. Código verificado por compilação cruzada (MinGW); aguardando teste no Windows.

## Feedback recebido após a etapa 2 (a tratar na etapa 4)
- A barra parece "à parte" da taskbar: fundo opaco escuro. Meta: fundo transparente, integrado.
- Ícones no lugar do texto "CPU/RAM".
- Tooltip ao passar o mouse, como o do Gerenciador de Tarefas.

## Próximas etapas
- [ ] Etapa 4: novo visual (Direct2D): fundo transparente, ícones desenhados (CPU, RAM, setas de rede), cores dinâmicas e tema claro/escuro
- [ ] Etapa 5: tooltip nativo ao passar o mouse (CPU, memória em GB, rede; disco: a decidir)
- [ ] Etapa 6: menu de configurações (lado, iniciar com o Windows)
- [ ] Etapa 7 (adiada): temperatura da CPU

## Ideias anotadas (fora do plano atual)
- Impedir duas instâncias do MyBar ao mesmo tempo (mutex).
- Suporte a vários monitores.
- Tratar taskbar em modo ocultar automaticamente.
- Modo alternativo com ícones de bandeja (estilo Compact Tray Meter).

# Como compilar e executar o MyBar (Windows 10/11)

Escrito para quem conhece Java mas nunca usou C++. Siga na ordem.

## O que você precisa instalar (uma vez só)

1. **Visual Studio** com o compilador C++ da Microsoft. Qualquer uma destas opções serve:
   - Visual Studio Community (2022 ou 2026), gratuito; ou
   - Build Tools para Visual Studio (2022 ou 2026), gratuito, sem o editor.
   - Em ambos, no instalador marque a carga de trabalho **"Desenvolvimento para desktop com C++"**.
   - Ela já inclui o **CMake**, então não precisa instalar à parte.
   - Download: https://visualstudio.microsoft.com/downloads/
2. **Git** (se ainda não tiver): https://git-scm.com/download/win

## Compilar

1. Abra o menu Iniciar e procure por **"Developer PowerShell for VS"** (o nome traz o ano da versão instalada). Abra.
   (Use esse terminal e não o PowerShell comum, porque ele já conhece o compilador.)
2. Vá até a pasta do projeto:
   ```
   cd C:\programming\my-bar
   ```
3. Gere os arquivos de build (cria a pasta `build`):
   ```
   cmake -S . -B build
   ```
   Repita este passo sempre que o `CMakeLists.txt` mudar ou arquivos `.cpp` novos forem adicionados (como na etapa 3, que trouxe `system_stats.cpp`).
4. Compile:
   ```
   cmake --build build --config Release
   ```
   Se terminar sem mensagens de erro, deu certo.

## Executar

```
.\build\Release\MyBar.exe
```

Uma pequena barra escura deve aparecer na taskbar, ao lado do relógio e dos ícones da bandeja, com duas linhas atualizadas a cada segundo:

```
CPU 30%  RAM 66%
↓ 1234  ↑ 56 Kb/s
```

- **CPU:** mesma medida do Gerenciador de Tarefas (pode diferir 1 ou 2 pontos, pois cada um amostra num instante diferente).
- **RAM:** percentual de memória em uso.
- **↓ / ↑:** download e upload em **kilobits** por segundo (Kb/s). Para comparar com o Gerenciador de Tarefas, que mostra Mbps: 1000 Kb/s = 1 Mbps.
- Só conta adaptadores físicos (Wi-Fi e cabo). Adaptadores virtuais (VirtualBox, VPN) são ignorados para não contar o mesmo tráfego duas vezes.
- Nos primeiros segundos a CPU e a rede podem mostrar 0, até a segunda leitura.

O visual ainda é provisório (texto em vez de ícones); ele muda na etapa 4.

## Fechar o MyBar

Clique com o **botão direito** na barrinha e escolha **Sair**.
(Plano B: Gerenciador de Tarefas, aba "Detalhes", finalizar `MyBar.exe`.)

## Trocar o lado da barra (temporário)

Abra `src/main.cpp` e altere a linha:
```
constexpr BarSide kBarSide = BarSide::Right;
```
- `BarSide::Right`: junto ao relógio (padrão)
- `BarSide::Left`: no canto esquerdo da taskbar

Depois recompile (passo 4). Na etapa 5 isso vira uma opção no menu.

## Recompilar depois de mudar o código

Feche o MyBar (botão direito, Sair) e repita o passo 4. O Windows não deixa sobrescrever o `.exe` enquanto ele está rodando.

## Limpar tudo e recomeçar

Apague a pasta `build` e repita os passos 3 e 4. A pasta `build` não vai para o GitHub (está no `.gitignore`).

## Problemas comuns

- **"cmake não é reconhecido"**: você não abriu o "Developer PowerShell for VS", ou a carga de trabalho C++ não foi instalada.
- **Erro falando de "generator" ou "Visual Studio"**: confirme que a carga de trabalho de C++ foi instalada.
- **Erro de link dizendo que não consegue abrir `MyBar.exe`**: o programa ainda está rodando. Feche-o pelo menu Sair.
- **A barra aparece em lugar estranho ou sobreposta a algo**: anote onde e me avise (Windows 11 e taskbar centralizada, por exemplo).

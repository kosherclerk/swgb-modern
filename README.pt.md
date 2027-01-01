<div align="center">

[English](README.md) · [Deutsch](README.de.md) · [Español](README.es.md) · [Français](README.fr.md) · [Polski](README.pl.md) · **Português (Brasil)** · [Українська](README.uk.md)

# SWGB Modern

**Jogue Star Wars: Galactic Battlegrounds em versões atuais do Windows e do Linux, com widescreen, 60 fps, texto nítido e zoom.**

[![Release](https://img.shields.io/github/v/release/kosherclerk/swgb-modern)](../../releases/latest)
[![Downloads](https://img.shields.io/github/downloads/kosherclerk/swgb-modern/total)](../../releases)
[![License: MIT](https://img.shields.io/github/license/kosherclerk/swgb-modern)](LICENSE)

[Instalação](#instalação) · [Recursos](#recursos) · [Desempenho](#desempenho) · [Mods](#mods) · [Ajuda](#ajuda) · [Documentação](#documentação)

<img src="docs/img/enhanced.jpg" alt="Uma missão de Clone Campaigns em widescreen com o SWGB Modern" width="900">

</div>

<details>
<summary>Ver a mesma cena no jogo original</summary>
<br>
<img src="docs/img/original.jpg" alt="A mesma missão na resolução original de 800x600" width="900">
</details>

O SWGB Modern funciona com o jogo base e com Clone Campaigns, da GOG ou do Steam. Você precisa da sua própria cópia do jogo.

## Instalação

1. Baixe o `SWGBModern.exe` da [versão mais recente](../../releases/latest). No Linux, baixe o `SWGBModern-linux-x64` e torne-o executável (`chmod +x SWGBModern-linux-x64`).
2. Abra o programa. Ele encontra o jogo automaticamente, mas você também pode escolher a pasta.
3. Escolha suas configurações e clique em **JOGAR**.

Você precisa do Windows 10 ou 11 de 64 bits, ou de um Linux de 64 bits. No Linux, o launcher ajuda você a [preparar o Wine](docs/Linux.md). O mod se instala sozinho na primeira vez que você clica em “Jogar”. Sempre inicie o jogo pelo launcher, porque ele [contorna problemas](docs/HowItWorks.md#game-versions) de algumas versões. Se você tem a versão da GOG e a do Steam, escolha uma na lista *Pasta do jogo*. Cada uma mantém as próprias configurações.

O mod só adiciona arquivos e nunca altera os do jogo. Se você já usa outro `ddraw.dll` ou `dsound.dll`, uma cópia dele é mantida. Para remover o mod, clique em *Desinstalar* no launcher.

<details>
<summary>Ver o launcher</summary>
<br>
<img src="docs/img/launcher.png" alt="A guia “Tela” do launcher (em inglês)" width="700">
</details>

## Recursos

| | Jogo original no Windows atual | Com o SWGB Modern |
|---|---|---|
| **Imagem** | Só 4:3, até 1280×1024 | Widescreen, sem bordas ou em janela |
| **Quadros por segundo** | 10–20 fps | Até 60 fps na mesma velocidade de jogo |
| **Uso do processador** | Um núcleo sempre em 100% | Quase zero nos menus, poucos por cento em batalha |
| **Controles de volume** | Mudam o volume do Windows | Só mudam o volume do jogo |
| **Alt+Tab** | Cores erradas e falhas | Funciona, e pode pausar o jogo |

### Gráficos
- **Widescreen de verdade**, com um painel de comando refeito para a tela mais larga.
- **Texto HD** redesenhado na resolução da sua tela.
- **Névoa de guerra suave** em vez do padrão quadriculado original.
- **Zoom** de 200% a 60%, com a roda do mouse ou o teclado. A interface mantém o mesmo tamanho.
- **Interface grande em 1440p e 4K.** Aumente só o painel e mantenha a visão ampla do mapa.
- **Rolagem fluida** a 60 fps, ou até 165 fps em monitores mais rápidos.
- **Cinco filtros de ampliação**, de pixels exatos a suavizado. O mod escolhe o melhor para a sua tela.
- **Seis renderizadores:** Direct3D 10.1, 11 e 12, Vulkan, OpenGL e software. Se um deles não funcionar no seu PC, o mod muda para outro.

<img src="docs/img/detail.jpg" alt="Esquerda: texto original e névoa quadriculada. Direita: texto HD e névoa suave" width="800">

<details>
<summary>Ver o jogo com a visão afastada</summary>
<br>
<img src="docs/img/zoom.jpg" alt="A mesma missão com a visão afastada e o painel no tamanho normal" width="900">
</details>

Prefere o visual original? Escolha o perfil *Fiel* para ter só as correções de compatibilidade, ou *Aprimorado* para ativar as melhorias visuais. Você pode mudar cada opção separadamente.

Quer deixar o jogo ou o Expanding Fronts exatamente como é, mas com uma imagem melhor? Escolha *Só a imagem* na guia “Jogar”. Assim, o mod só desenha o jogo na sua tela. Você pode escolher isso separadamente para cada versão.

### Som e conforto
- Novo motor de áudio com som melhor. Ele usa sempre o dispositivo de áudio padrão do Windows.
- O mouse fica dentro do jogo, nas batalhas e nos menus. Alt+Tab ou a tecla Windows o libera.
- Os vídeos de introdução voltam a funcionar. Se o codec antigo faltar no Windows, o launcher pode convertê-los para você.
- Salvamento automático nas partidas de um jogador, e cópias quando você salva por cima de um jogo existente.
- Launcher em português, alemão, espanhol, francês, inglês, polonês e ucraniano.
- Editor de atalhos de teclado no launcher.
- Verificação do multijogador, que encontra arquivos diferentes antes que eles tirem a partida de sincronia.
- Escolha quanto do mapa você vê, igual em qualquer tela. No multijogador, você pode dar a todos a mesma visão, para que um monitor maior não seja uma vantagem.
- Ordens mais rápidas no multijogador: as unidades reagem em cerca de 0,1 segundo em vez de 0,4.
- Modo opcional de 4 GB de memória.
- Gerenciador de mods integrado, compatível com o Expanding Fronts.

### Estabilidade
- Se um driver de vídeo fizer o jogo falhar várias vezes, o mod muda para outro renderizador.
- As mudanças no jogo são feitas só na memória. Jogadores com e sem o mod podem jogar juntos.
- Correções de dois erros que podiam tirar partidas em rede de sincronia, um com os Gungans e outro no Expanding Fronts.
- Correção de uma falha do Expanding Fronts quando outro jogador entra na sua partida.
- Os despejos de memória ficam no seu PC. Nada é enviado.

## Desempenho

A mesma missão em 4K, comparada com o [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw) 7.1, um wrapper popular para jogos antigos em DirectDraw. O uso do processador é o de um único núcleo.

| | Processador nos menus | Processador em batalha | Processador na rolagem | Placa de vídeo | FPS na rolagem |
|---|---:|---:|---:|---:|---:|
| cnc-ddraw | 100% | 99% | 98% | 2% | 9 |
| cnc-ddraw com o limitador de velocidade dele | 99% | 35% | 34% | 2% | 15 |
| **SWGB Modern**, visual original | **3%** | **6%** | **6%** | 1% | 16 |
| **SWGB Modern**, widescreen a 60 fps | **2%** | **9%** | **17%** | 2% | **53** |
| **SWGB Modern**, todas as melhorias | **1%** | **12%** | **21%** | 3% | **52** |

O cnc-ddraw é compatível com centenas de jogos e também roda no macOS e em versões antigas do Windows. O SWGB Modern só é compatível com este jogo, e por isso pode acrescentar coisas que um wrapper geral não consegue. Veja a [comparação completa](docs/Comparison.md) ou [como os testes foram feitos](docs/Performance.md).

## Mods

Para adicionar um mod, abra a guia **Mods**, clique em *Adicionar um mod...* e escolha a pasta com os arquivos dele. Se o mod vier compactado, extraia-o primeiro. Depois, ele aparece na lista de versões que você pode iniciar.

Cada mod tem sua própria cópia completa do jogo com jogos salvos separados, então ele não estraga seu jogo original nem outros mods. Uma cópia ocupa cerca de 0,8 GB mais o tamanho do mod. Quando você remove um mod, a cópia dele vai para a Lixeira.

O launcher avisa se um mod contém arquivos danificados ou feitos para o Age of Empires II.

**Multijogador:** todos precisam do mesmo *código das regras*, que aparece na guia “Mods”. É uma soma de verificação dos dados de unidades, IA e mapas. Se os códigos forem diferentes, a partida vai perder a sincronia.

Para o Expanding Fronts, veja [a página dele](docs/ExpandingFronts.md).

## Ajuda

- **O jogo não inicia.** Tente de novo. Depois de duas falhas seguidas, o mod muda para outro renderizador. Você também pode escolher um na guia “Tela”.
- **O mod não é instalado.** Se o jogo estiver em `Program Files`, abra o launcher uma vez como administrador.
- **As partidas por LAN ou IP não funcionam.** Ative o DirectPlay na guia “Correções”.
- **Outro problema.** Ative o *diagnóstico* na guia “Atualizações” e pressione **Ctrl+Shift+F12** quando ele acontecer. Depois, anexe a captura a uma [issue no GitHub](../../issues).

Veja mais em [Troubleshooting](docs/Troubleshooting.md) (em inglês).

**Atalhos:** Alt+Enter alterna entre tela cheia e janela. A roda do mouse ou Ctrl+Mais e Ctrl+Menos controlam o zoom, se ele estiver ativado, e Ctrl+Backspace volta para 100%. Qualquer tecla pula um vídeo de introdução, e Esc pula todos.

## Documentação

Estas páginas só existem em inglês.

| | |
|---|---|
| [Troubleshooting](docs/Troubleshooting.md) | Problemas comuns e como relatar um erro |
| [Settings](docs/Settings.md) | Todas as opções do `SWGBModern.ini` |
| [Comparison](docs/Comparison.md) | O mod comparado com cnc-ddraw, dgVoodoo2 e DDrawCompat |
| [Performance](docs/Performance.md) | Medições e como fazê-las |
| [Expanding Fronts](docs/ExpandingFronts.md) | Como usar o mod com o Expanding Fronts |
| [Linux](docs/Linux.md) | Preparação, com os comandos de cada distribuição |
| [How the mod works](docs/HowItWorks.md) | Cada recurso e como ele é feito |
| [How multiplayer works](docs/Multiplayer.md) | Ordens mais rápidas, mensagens perdidas, a mesma câmera para todos e partidas fora de sincronia |
| [How the original game works](docs/GameEngine.md) | O que descobrimos sobre o motor: telas, tempos, multijogador e erros |
| [Rendering](docs/Rendering.md) | Como uma imagem vai do jogo até a sua tela |
| [Color pipeline](docs/ColorPipeline.md) | Os formatos de imagem, as paletas e as funções de desenho do jogo |
| [Building and testing](docs/Development.md) | Para desenvolvedores |
| [Contributing](CONTRIBUTING.md) | Como ajudar no projeto |
| [Security policy](SECURITY.md) | Como relatar um problema de segurança em particular |

## Licença

MIT, veja [LICENSE](LICENSE). O SWGB Modern não tem ligação com Lucasfilm, LucasArts, Disney, Ensemble Studios ou GOG. Ele não contém arquivos do jogo.

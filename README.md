# desenvolvimento-de-jogos
Projeto realizado para obtenção de nota na disciplina de Desenvolvimento de Jogos

| Requisito | Como está implementado |
|---|---|
| Jogador | NPC verde (`PLAYER_ID = 100`), controlado com as setas (e WASD) |
| Objetivo | Sobreviver (HP > 0) e maximizar pontos; HP = 0 → derrota |
| Obstáculo ou inimigo | Ambos: NPCs inimigos, obstáculos fixos e caixas móveis |
| Biblioteca SFML | Janela, sprites, textos (`sf::Text`) e desenho de paredes (`sf::VertexArray`) |
| Personagem móvel (setas) | Setas + WASD, com atrito ao soltar a tecla |
| Cenário (gerador de masmorra + TileMap) | `Dungeon2D` (BSP: salas + corredores) rasterizado por `TileMap` a cada partida |
| Placar em texto: vidas e pontos | `HUD` com `sf::Text`: `HP: n   PTS: n` |
| NPC inimigo | Persegue o jogador (`PathFind` A* + `BehaviorTree`), atira e respawna ao morrer |
| Classe Gerente de Colisão | `CollisionManager`: lista interna de coisas do jogo + método que devolve pares de colisão, identificados por `EntityId` |
| Física: região com vento | `WindSystem`: regiões no mapa com rajadas intermitentes que empurram jogador, inimigos e caixas móveis |
| Projétil | Jogador (Espaço) e inimigos atiram |
| Item adicional | Power-ups largados por inimigos (50%): +1 vida ou dobro de pontos (10 s) |

### Controles

- **Setas / WASD** — mover
- **Espaço** — atirar (mira automática no inimigo mais próximo)
- **Tab** — alternar a mira entre os inimigos (por distância); ao fim do ciclo, volta à mira automática
- **Enter** — começar / voltar ao menu
- **Esc** — sair

# Como compilar

**Dependências:** um compilador C++17 (`g++` ou `clang++`), a biblioteca **SFML 2** e `pkg-config`.

Instale no seu sistema:

```bash
# Debian / Ubuntu
sudo apt install g++ libsfml-dev pkg-config

# Fedora
sudo dnf install gcc-c++ SFML-devel pkgconf

# Arch
sudo pacman -S gcc sfml pkg-config
```

Compile (de dentro da raiz do repositório):

```bash
g++ -std=c++17 -Wall -Wextra -I source source/*.cpp \
  $(pkg-config --cflags --libs sfml-graphics sfml-window sfml-system) -o game
```

Com `clang++` o comando é idêntico, trocando o compilador:

```bash
clang++ -std=c++17 -Wall -Wextra -I source source/*.cpp \
  $(pkg-config --cflags --libs sfml-graphics sfml-window sfml-system) -o game
```

Execute a partir da raiz do repositório (o jogo lê `assets/font.ttf`):

```bash
./game
```

Observações:

- `source/*.cpp` já inclui o `main.cpp` — um único comando compila o jogo inteiro.
- Sem a fonte em `assets/font.ttf`, placar e menus aparecem sem texto (aviso no terminal); os sprites atuais são retângulos coloridos provisórios.
- Se o `pkg-config` não existir no seu sistema, instale-o junto com os pacotes acima (ele informa os caminhos do SFML ao compilador).



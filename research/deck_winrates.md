# Taxa de vitoria dos baralhos 1x1 (bot contra bot), 2026-11-19

Comando: `build\matchups.exe build\data 200` (fonte: `tools/matchups.cpp`). Todos os baralhos jogam contra todos, 200 partidas por par, metade em cada assento; empate ou limite de turnos vale meia vitoria.
Mede o baralho nas maos do bot do projeto, nao nas de uma pessoa: baralho que depende de escolhas inteligentes sai subestimado, baralho que so ataca sai superestimado. Os 4 Doubles ficam de fora (feitos para 2x2).

```
Round-robin com o bot, 18 baralhos 1x1, 200 partidas por par (metade em cada assento)

#   baralho                 vitorias      melhor confronto                    pior confronto
1   O Lich                  87.8%         Princesa Caroço 100%               Prismo 56%
2   Prismo                  83.1%         Cake 100%                           O Lich 44%
3   Magic Man               81.9%         Princesa Caroço 100%               O Lich 25%
4   Peppermint Butler       77.1%         Princesa Caroço 98%                Prismo 34%
5   Flame Princess          74.6%         Princesa Caroço 99%                O Lich 31%
6   Jake                    66.5%         Cake 98%                            Prismo 18%
7   Marceline               53.5%         Princesa Caroço 93%                O Lich 3%
8   Fern                    53.3%         Princesa Caroço 87%                O Lich 10%
9   Ice King                47.8%         Princesa Caroço 87%                O Lich 10%
10  Finn                    45.0%         Princesa Caroço 90%                O Lich 5%
11  Gunter                  36.9%         Lemongrab 73%                       O Lich 5%
12  Lady Rainicorn          36.5%         Princesa Caroço 74%                O Lich 4%
13  Fionna                  36.4%         Lemongrab 84%                       Magic Man 2%
14  BMO                     36.3%         Lemongrab 80%                       Magic Man 2%
15  Princesa Jujuba         30.3%         Princesa Caroço 74%                O Lich 1%
16  Cake                    20.4%         Princesa Caroço 68%                Magic Man 0%
17  Lemongrab               17.6%         Princesa Caroço 55%                O Lich 4%
18  Princesa Caroço        14.9%         Lemongrab 45%                       O Lich 0%

```

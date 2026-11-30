# Fechadura Eletrônica com RFID e ESP32

Fechadura eletrônica controlada por cartão RFID e administrada pela rede.

**O problema:** a chave física não registra quem entrou, pode ser copiada sem ninguém saber e, quando é perdida, obriga a trocar a fechadura.

**A solução:**
- Cada pessoa tem um cartão próprio.
- O ESP32 lê o cartão no RC522, confere se ele está autorizado e aciona a fechadura solenoide por um relé.
- O ESP32 também funciona como **servidor HTTP**. Pelo navegador, com login, dá para ver o log de acessos, cadastrar e apagar cartões e abrir a porta à distância.

Projeto do TDE da disciplina **Conectividade em Sistemas Ciberfísicos**: PUCPR, Engenharia de Software, Turma 2ºA, Prof. Fábio Bettio.

## Versão 2: correções pedidas na apresentação

| Pedido do professor | O que foi feito |
|---|---|
| Fixar o leitor RFID na maquete | Parede nova com um bolso atrás para o RC522; na frente aparece só a marca de onde aproximar o cartão |
| Log de acessos na memória flash | O log passou da RAM para a flash (`Preferences`): os 30 eventos mais recentes sobrevivem a desligar e reiniciar |
| Interface web mais visual e funcional | Painel novo que se atualiza sozinho (rota `/status` em JSON), com status em destaque, contadores, log colorido com filtros e confirmações na tela |
| Estabilidade durante a demonstração | Liga e lê cartões sem Wi-Fi, reconecta sozinho, reinicia o leitor RC522 depois de cada abertura e dá um pulso curto na fechadura com intervalo de descanso |

A maquete também foi corrigida: a porta ganhou um rebaixo no formato real da plaquinha do pino (que tem o meio afundado 3 mm) e a fechadura passou a ficar embutida 5,5 mm na parede, para o pino entrar o suficiente e travar.

## Integrantes

| Nome | RA |
|---|---|
| Eduardo Reis Silva | 40126490 |
| Gabriel Cavalheiro de Oliveira | 40128957 |
| Gabriel Ramos Lucena Campos | 40129930 |
| Kauan Gomes Pains | 40120737 |
| Rodolfo Loures Bueno Belle | 40130664 |

## Arquitetura da solução

![Arquitetura](docs/arquitetura.png)

**Cartão autorizado:**
- a fechadura destrava por 2 segundos e trava sozinha;
- o log registra `LIBERADO`.

**Cartão desconhecido:**
- a porta continua travada;
- o log registra `NEGADO`.

**Pela página web:**
- abrir a porta;
- cadastrar o último cartão lido;
- apagar cartões;
- ver o log e o status, que se atualizam sozinhos a cada 1,5 s (*polling* da rota `/status`).

A lista de cartões e o log de acessos ficam na memória flash (`Preferences`) e não se perdem ao desligar. O ESP32 liga e lê cartões mesmo sem Wi-Fi, e reconecta sozinho quando a rede volta.

O fluxo completo, do cartão até a porta, está em [docs/fluxo.png](docs/fluxo.png).

## Hardware utilizado

| Peça | Função |
|---|---|
| ESP32 DevKit | Microcontrolador com Wi-Fi: roda o código e é o servidor web |
| Leitor RFID RC522 (13,56 MHz) | Sensor: lê o UID do cartão e envia ao ESP32 por SPI |
| Cartões e chaveiros MIFARE | Credencial de cada pessoa |
| Módulo relé 5 V (SRD-05VDC) | Atuador: o sinal do ESP32 liga o circuito de 12 V |
| Fechadura solenoide 12 V | Trava e destrava a porta. Fica trancada sem energia (*fail-secure*) |
| Fonte 12 V 2 A + adaptador P4 com bornes | Alimenta só a fechadura |
| Diodo 1N4007 | Proteção contra o pico de tensão da bobina |
| Jumpers e protoboard | Ligações |
| Maquete impressa em 3D | Base, parede (com bolso do RC522 e encaixe da fechadura), porta e luva da fechadura ([docs/maquete_3d](docs/maquete_3d)) |

### Diagrama de conexões (pinagem)

![Esquema de ligação](docs/esquematico.png)

| RC522 | ESP32 |
|---|---|
| SDA (SS) | GPIO 5 |
| SCK | GPIO 18 |
| MOSI | GPIO 23 |
| MISO | GPIO 19 |
| RST | GPIO 27 |
| 3.3V | 3V3 |
| GND | GND |

| Relé | Ligação |
|---|---|
| S (sinal) | GPIO 32 |
| + | VIN (5 V) |
| − | GND |
| COM | + da fonte 12 V |
| NO | fio vermelho da fechadura |
| NC | não usado |

O fio preto da fechadura vai no − da fonte 12 V. O diodo fica em paralelo com a bobina, com a faixa no lado do fio vermelho. Os 12 V nunca chegam ao ESP32: os dois circuitos só se encontram no relé.

## API HTTP

O servidor roda na porta 80 e todas as rotas exigem login (**HTTP Basic Auth**). Sem usuário e senha, ou com senha errada, o servidor responde **401** e não executa nada. Cada tentativa recusada fica registrada no log com o IP de origem.

| Método | Rota | Parâmetros | O que faz | Respostas |
|---|---|---|---|---|
| GET | `/` | — | Página de administração | 200, 401 |
| GET | `/status` | — | Estado da porta, cartões, log e rede em JSON (usado pela página) | 200, 401 |
| POST | `/abrir` | — | Destrava a porta por 2 s | 303, 429 (fechadura em descanso), 401 |
| POST | `/cadastrar` | `uid`, `nome` | Cadastra um cartão | 303, 400 (campos vazios), 409 (já existe), 507 (lista cheia), 401 |
| POST | `/apagar` | `uid` | Remove um cartão | 303, 404 (não existe), 401 |
| GET | `/log` | — | Linhas do log de acessos (HTML) | 200, 401 |
| GET | `/ultimo` | — | UID do último cartão lido | 200, 401 |
| POST | `/limpar-log` | — | Apaga o log da flash | 303, 401 |

As ações que mudam o estado só aceitam POST. Por isso, um GET em `/abrir` retorna 404 e não abre a porta.

**Exemplo com cURL:**
```
curl -u admin:1234 -X POST http://192.168.0.13/abrir
```

## Instalação e execução

1. Instale a **Arduino IDE** e o pacote de placas **esp32** (Espressif) no Gerenciador de Placas.
2. Instale a biblioteca **MFRC522** no Gerenciador de Bibliotecas.
3. Abra `src/esp32/fechadura_web/fechadura_web.ino` (o `pagina.h`, com a interface, precisa estar na mesma pasta) e troque `NOME_DA_REDE` e `SENHA_DA_REDE` pelos dados do seu Wi-Fi. A rede precisa ser **2,4 GHz**.
4. Selecione a placa **ESP32 Dev Module** e a porta COM, e carregue o código.
5. Abra o Monitor Serial a 115200 baud e aperte **EN**. O Monitor mostra o endereço, por exemplo `http://192.168.0.13`. Também dá para usar `http://fechadura.local`.
6. Num aparelho na mesma rede, abra o endereço no navegador. O login padrão é **admin / 1234**, definido em `WEB_USUARIO` e `WEB_SENHA`.
7. Ligue a fonte de 12 V. Ela pode ficar conectada, porque o relé só energiza a fechadura durante a abertura.

**Cliente:** a interface web fica em `src/esp32/fechadura_web/pagina.h` e é servida pelo próprio ESP32 na rota `/`; os dados chegam pela rota `/status`. Em `src/client/` estão uma cópia legível dessa página (`index.html` e `app.js`) e o cliente de testes em linha de comando, `testar_rotas.bat`.

## Testes

O script `src/client/testar_rotas.bat` (Windows, cURL) testa todas as rotas, inclusive o login, e salva o resultado em `resultado_testes_curl.txt`.

- **Rotas:** as 15 requisições retornaram o código esperado: 401 sem login, 200, 303, 400, 404 e 409.
- **Carga:** 20 requisições seguidas, todas com 200, com tempo médio de **44 ms**.
- **Sem Wi-Fi:** com o roteador desligado, o cartão cadastrado continuou abrindo e o chaveiro continuou negado. Os eventos apareceram no log quando a rede voltou.
- **Flash:** a lista de cartões se manteve após reiniciar o ESP32.
- **Versão 2, log na flash:** depois de desligar o sistema de um dia para o outro, o log continuou mostrando os eventos do dia anterior, abaixo do registro "Sistema iniciado".
- **Versão 2, leitor:** o mesmo cartão passou a ser liberado várias vezes seguidas (antes o RC522 parava depois da primeira abertura).

## Screenshots

| Ciclo completo: negado, cadastrado, liberado e removido | Login exigido pela página |
|---|---|
| ![Ciclo](docs/evidencias/19%20-%20Ciclo%20completo%20negado%20cadastrado%20liberado%20removido.png) | ![Login](docs/evidencias/20%20-%20Login%20exigido%20pela%20pagina%20(HTTP%20Basic%20Auth).png) |

| Log durante o teste sem Wi-Fi | Fechadura liberando o pino |
|---|---|
| ![Sem Wi-Fi](docs/evidencias/22%20-%20Log%20registrado%20durante%20teste%20sem%20Wi-Fi.png) | ![Fechadura](docs/evidencias/24%20-%20Fechadura%20liberou%20o%20pino%20ao%20ser%20energizada.jpg) |

Todas as evidências estão em [docs/evidencias](docs/evidencias). A demonstração em vídeo foi feita ao vivo na apresentação.

## Estrutura do repositório

```
docs/
  arquitetura.png        diagrama da solução
  esquematico.png        esquema de ligação (pinagem)
  fluxo.png              fluxo do cartão até a porta
  Relatorio_TDE_Fechadura_Eletronica.pdf
  evidencias/            fotos e prints dos testes
  maquete_3d/            arquivos STL da maquete impressa em 3D
src/
  esp32/
    fechadura_web/       código final do ESP32 (fechadura_web.ino + pagina.h com a interface)
    testes/              códigos usados para testar cada peça
  client/
    index.html, app.js   interface web (cópia da página servida pelo ESP32)
    testar_rotas.bat     testes das rotas HTTP com cURL
    resultado_testes_curl.txt
README.md
.gitignore
```

## Limitações conhecidas

- O sistema autentica o **cartão**, não a pessoa: o UID de um cartão MIFARE Classic pode ser clonado. Uma versão futura usaria MIFARE DESFire ou cartão + PIN.
- A página tem login, mas sem HTTPS a senha trafega sem criptografia na rede, e ela é fixa no código.
- O log guarda só os 30 eventos mais recentes, e a hora depende da internet (NTP); sem ela, os eventos mostram o tempo desde que o ESP32 ligou.
- O circuito funciona sem o diodo 1N4007, mas sem ele o pico de tensão da bobina pode afetar o leitor; o firmware compensa reiniciando o RC522 depois de cada abertura.

## Contribuições

- Gabriel Cavalheiro de Oliveira: montagem e testes do hardware (ESP32, RC522, relé e fechadura), firmware do ESP32, testes das rotas HTTP, maquete impressa em 3D, documentação do repositório e relatório técnico; demonstração ao vivo na apresentação.

- Gabriel Ramos Lucena Campos: definição do problema e da proposta do projeto; abertura da apresentação.

- ⁠Rodolfo Loures Bueno Belle: estudo e apresentação do hardware (componentes, ligações e separação dos circuitos de controle e de 12 V).

- Kauan Gomes Pains: estudo e apresentação da parte de rede e do código (servidor HTTP, rotas, protocolos TCP/HTTP e login).

- Eduardo Reis Silva: análise de segurança e limitações do sistema;
conclusão da apresentação.

// Fechadura eletrônica com RFID + servidor HTTP (ESP32) - versão 2 (recuperação)
// Ligação: RC522 SDA=D5 SCK=D18 MOSI=D23 MISO=D19 RST=D27 | Relé S=D32
//
// O que mudou da versão 1:
//  - Log de acessos gravado na flash (não se perde ao reiniciar)
//  - Liga e funciona mesmo sem Wi-Fi, e reconecta sozinho se a rede cair
//  - Confere o leitor RC522 a cada 5 s e reinicia ele se parar de responder
//  - Pulso curto na fechadura + intervalo mínimo entre aberturas (não esquenta)
//  - Página nova: painel atualizado ao vivo, sem recarregar (rota /status em JSON)
//  - Endereço fixo pelo nome: http://fechadura.local

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Preferences.h>
#include <time.h>
#include "pagina.h"          // HTML/CSS/JS da interface (gravado na flash)

// ===== Wi-Fi: troque pelo nome e senha da rede (precisa ser 2,4 GHz) =====
const char* SSID  = "NOME_DA_REDE";
const char* SENHA = "SENHA_DA_REDE";

// ===== Login da página web (HTTP Basic Auth) =====
const char* WEB_USUARIO = "admin";
const char* WEB_SENHA   = "1234";

// ===== Pinos e configuração =====
#define SS_PIN          5
#define RST_PIN         27
#define RELAY_PIN       32
#define TEMPO_ABERTA    2000   // ms que a fechadura fica energizada (pulso curto)
#define INTERVALO_MIN   3000   // ms de descanso da bobina antes de abrir de novo
#define MESMO_CARTAO_MS 2500   // ignora o mesmo cartão encostado repetidas vezes
#define MAX_CARTOES     20
#define MAX_LOG         30

MFRC522 rfid(SS_PIN, RST_PIN);
WebServer server(80);         // servidor HTTP na porta 80 (TCP)
Preferences prefs;            // memória flash (cartões e log sobrevivem ao desligar)

String cartoes[MAX_CARTOES];  // UIDs autorizados
String nomes[MAX_CARTOES];    // nome do dono de cada cartão
int totalCartoes = 0;

// Log em "fila circular": quando enche, o evento novo substitui o mais antigo.
// Cada evento é guardado como "T|hora|texto", onde T é o tipo:
// L=liberado  N=negado  C=cadastro  R=remoção  S=sistema  A=alerta
String logAcessos[MAX_LOG];
int logProx = 0;              // posição onde entra o próximo evento
int logQtd  = 0;              // quantos eventos existem

String ultimoUID = "";        // último cartão lido (para cadastrar)
unsigned long ultimoUIDEm = 0;
bool portaAberta = false;
unsigned long abriuEm = 0, fechouEm = 0;
unsigned long ultimaChecagemLeitor = 0, ultimaTentativaWiFi = 0;
bool wifiEstavaConectado = false;
bool leitorReiniciado = true;
unsigned long ultimoReinicioPreventivo = 0;
int numeroInicio = 0;         // quantas vezes o ESP32 já ligou

// ---------- Utilitários ----------
String horaAtual() {
  struct tm t;
  if (getLocalTime(&t, 10)) {
    char buf[20];
    strftime(buf, sizeof(buf), "%d/%m %H:%M:%S", &t);
    return String(buf);
  }
  return "sem hora +" + String(millis() / 1000) + "s";  // sem internet: tempo desde que ligou
}

// Escapa texto para colocar dentro de JSON (aspas, barra e quebras de linha)
String json(String s) {
  s.replace("\\", "\\\\"); s.replace("\"", "\\\""); s.replace("\n", " "); s.replace("\r", " "); s.replace("\t", " ");
  return "\"" + s + "\"";
}

// Evita que um nome digitado injete HTML na página
String escapar(String s) {
  s.replace("&", "&amp;"); s.replace("<", "&lt;"); s.replace(">", "&gt;"); s.replace("\"", "&quot;");
  return s;
}

int buscarCartao(String uid) {
  for (int i = 0; i < totalCartoes; i++) if (cartoes[i] == uid) return i;
  return -1;
}

// ---------- Log de acessos (RAM + flash) ----------
// k = 0 é o evento mais recente
String eventoLog(int k) {
  return logAcessos[(logProx - 1 - k + MAX_LOG) % MAX_LOG];
}

void registrar(char tipo, String texto) {
  texto.replace("|", "/");
  String e = String(tipo) + "|" + horaAtual() + "|" + texto;
  logAcessos[logProx] = e;

  // grava só a posição que mudou: poucos bytes por evento, poupa a flash
  prefs.begin("log", false);
  prefs.putString(("e" + String(logProx)).c_str(), e);
  logProx = (logProx + 1) % MAX_LOG;
  if (logQtd < MAX_LOG) logQtd++;
  prefs.putInt("prox", logProx);
  prefs.putInt("qtd", logQtd);
  prefs.end();

  Serial.println(e);
}

void carregarLog() {
  prefs.begin("log", true);
  logProx = prefs.getInt("prox", 0);
  logQtd  = prefs.getInt("qtd", 0);
  for (int i = 0; i < MAX_LOG; i++) logAcessos[i] = prefs.getString(("e" + String(i)).c_str(), "");
  prefs.end();
}

void limparLog() {
  prefs.begin("log", false);
  prefs.clear();
  prefs.end();
  for (int i = 0; i < MAX_LOG; i++) logAcessos[i] = "";
  logProx = 0; logQtd = 0;
}

// ---------- Cartões na flash ----------
void salvarCartoes() {
  prefs.begin("fechadura", false);
  prefs.clear();
  prefs.putInt("total", totalCartoes);
  for (int i = 0; i < totalCartoes; i++) {
    prefs.putString(("u" + String(i)).c_str(), cartoes[i]);
    prefs.putString(("n" + String(i)).c_str(), nomes[i]);
  }
  prefs.end();
}

void carregarCartoes() {
  prefs.begin("fechadura", true);
  totalCartoes = prefs.getInt("total", 0);
  for (int i = 0; i < totalCartoes; i++) {
    cartoes[i] = prefs.getString(("u" + String(i)).c_str(), "");
    nomes[i]   = prefs.getString(("n" + String(i)).c_str(), "");
  }
  prefs.end();
}

// ---------- Fechadura ----------
// A bobina precisa descansar entre uma abertura e outra
bool podeAbrir() {
  return !portaAberta && (fechouEm == 0 || millis() - fechouEm >= INTERVALO_MIN);
}

void abrirPorta(String origem) {
  digitalWrite(RELAY_PIN, HIGH);
  portaAberta = true;
  abriuEm = millis();
  registrar('L', "LIBERADO - " + origem);
}

void lerCartao() {
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1) uid += " ";
  }
  uid.toUpperCase();
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  // mesmo cartão parado em cima do leitor: não repete o evento
  if (uid == ultimoUID && millis() - ultimoUIDEm < MESMO_CARTAO_MS) { ultimoUIDEm = millis(); return; }
  ultimoUID = uid;
  ultimoUIDEm = millis();

  int i = buscarCartao(uid);
  if (i < 0)             registrar('N', "NEGADO - cartao desconhecido " + uid);
  else if (podeAbrir())  abrirPorta("Cartao " + uid + " (" + nomes[i] + ")");
  // cartão válido durante o descanso da bobina: só ignora
}

// ---------- Estabilidade ----------
// Se o RC522 parar de responder (mau contato, ruído), reinicia o leitor
void reiniciarLeitor() {
  rfid.PCD_Init();
  rfid.PCD_SetAntennaGain(rfid.RxGain_max);
}

// O pico da bobina da fechadura (sem diodo) pode deixar o RC522 "surdo":
// ele continua respondendo, mas para de detectar cartões. Por isso o leitor
// é reiniciado logo depois de cada acionamento e, por precaução, a cada 30 s.
void checarLeitor() {
  if (fechouEm != 0 && !leitorReiniciado && millis() - fechouEm >= 300) {
    reiniciarLeitor();
    leitorReiniciado = true;
  }
  if (millis() - ultimaChecagemLeitor < 5000) return;
  ultimaChecagemLeitor = millis();
  byte v = rfid.PCD_ReadRegister(rfid.VersionReg);
  if (v == 0x00 || v == 0xFF) {
    registrar('A', "Leitor RFID sem resposta - reiniciando o leitor");
    reiniciarLeitor();
  } else if (millis() - ultimoReinicioPreventivo >= 30000) {
    ultimoReinicioPreventivo = millis();
    reiniciarLeitor();
  }
}

// Reconecta o Wi-Fi sem travar a leitura de cartões
void checarWiFi() {
  bool conectado = WiFi.status() == WL_CONNECTED;
  if (conectado && !wifiEstavaConectado) {
    registrar('S', "Wi-Fi conectado - " + WiFi.localIP().toString());
    Serial.println("Acesse: http://" + WiFi.localIP().toString() + "  ou  http://fechadura.local");
    MDNS.end();
    MDNS.begin("fechadura");
    MDNS.addService("http", "tcp", 80);
  }
  if (!conectado && wifiEstavaConectado) registrar('A', "Wi-Fi caiu - cartoes continuam funcionando");
  wifiEstavaConectado = conectado;

  if (!conectado && millis() - ultimaTentativaWiFi >= 10000) {
    ultimaTentativaWiFi = millis();
    WiFi.disconnect();
    WiFi.begin(SSID, SENHA);
  }
}

// ---------- Rotas HTTP ----------
// Pede usuario e senha antes de qualquer rota (HTTP Basic Auth)
bool autorizado() {
  if (server.authenticate(WEB_USUARIO, WEB_SENHA)) return true;
  if (server.hasHeader("Authorization"))   // tentou entrar com senha errada
    registrar('A', "LOGIN RECUSADO - " + server.client().remoteIP().toString());
  server.requestAuthentication(BASIC_AUTH, "Fechadura", "Acesso negado: login necessario");
  return false;
}

void voltarInicio() {
  server.sendHeader("Location", "/");
  server.send(303);
}

void paginaInicial() {   // GET /  (a página é fixa; os dados vêm de /status)
  if (!autorizado()) return;
  server.send_P(200, "text/html; charset=utf-8", PAGINA);
}

void rotaStatus() {      // GET /status  (JSON pedido pela página a cada 1,5 s)
  if (!autorizado()) return;
  String j = "{\"porta\":" + json(portaAberta ? "DESTRAVADA" : "TRAVADA");
  j += ",\"ultimo\":" + json(ultimoUID);
  j += ",\"ultimoHa\":" + String(ultimoUID == "" ? -1 : (long)((millis() - ultimoUIDEm) / 1000));
  j += ",\"wifi\":" + String(WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0);
  j += ",\"ip\":" + json(WiFi.localIP().toString());
  j += ",\"ligado\":" + String(millis() / 1000);
  j += ",\"inicio\":" + String(numeroInicio);
  j += ",\"cartoes\":[";
  for (int i = 0; i < totalCartoes; i++) {
    if (i) j += ",";
    j += "{\"uid\":" + json(cartoes[i]) + ",\"nome\":" + json(nomes[i]) + "}";
  }
  j += "],\"log\":[";
  for (int k = 0; k < logQtd; k++) {
    String e = eventoLog(k);
    int a = e.indexOf('|'), b = e.indexOf('|', a + 1);
    if (a < 0 || b < 0) continue;            // posição vazia ou corrompida: pula
    if (j.endsWith("}")) j += ",";
    j += "{\"t\":" + json(e.substring(0, a)) + ",\"h\":" + json(e.substring(a + 1, b)) + ",\"x\":" + json(e.substring(b + 1)) + "}";
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

void rotaAbrir() {       // POST /abrir
  if (!autorizado()) return;
  if (!podeAbrir()) { server.send(429, "text/plain", "Aguarde a fechadura descansar"); return; }
  abrirPorta("Navegador (" + server.client().remoteIP().toString() + ")");
  voltarInicio();
}

void rotaCadastrar() {   // POST /cadastrar
  if (!autorizado()) return;
  String uid = server.arg("uid");  uid.trim();  uid.toUpperCase();
  String nome = server.arg("nome"); nome.trim();
  if (uid.length() == 0 || nome.length() == 0) { server.send(400, "text/plain", "UID e nome sao obrigatorios"); return; }
  if (buscarCartao(uid) >= 0) { server.send(409, "text/plain", "Cartao ja cadastrado"); return; }
  if (totalCartoes >= MAX_CARTOES) { server.send(507, "text/plain", "Limite de cartoes atingido"); return; }

  cartoes[totalCartoes] = uid;
  nomes[totalCartoes] = nome.substring(0, 30);
  totalCartoes++;
  salvarCartoes();
  registrar('C', "Cartao cadastrado: " + uid + " (" + nome + ")");
  voltarInicio();
}

void rotaApagar() {      // POST /apagar
  if (!autorizado()) return;
  String uid = server.arg("uid");
  int i = buscarCartao(uid);
  if (i < 0) { server.send(404, "text/plain", "Cartao nao encontrado"); return; }

  String nome = nomes[i];
  for (int j = i; j < totalCartoes - 1; j++) { cartoes[j] = cartoes[j + 1]; nomes[j] = nomes[j + 1]; }
  totalCartoes--;
  salvarCartoes();
  registrar('R', "Cartao removido: " + uid + " (" + nome + ")");
  voltarInicio();
}

void rotaLimparLog() {   // POST /limpar-log
  if (!autorizado()) return;
  limparLog();
  registrar('S', "Log apagado pelo navegador (" + server.client().remoteIP().toString() + ")");
  voltarInicio();
}

void rotaLog() {         // GET /log  (linhas do log em HTML, usado nos testes com cURL)
  if (!autorizado()) return;
  String h = "";
  for (int k = 0; k < logQtd; k++) {
    String e = eventoLog(k);
    int a = e.indexOf('|'), b = e.indexOf('|', a + 1);
    if (a < 0 || b < 0) continue;
    h += "<tr><td>" + escapar(e.substring(a + 1, b) + " - " + e.substring(b + 1)) + "</td></tr>";
  }
  if (logQtd == 0) h += "<tr><td>Sem registros</td></tr>";
  server.send(200, "text/html; charset=utf-8", h);
}

void rotaUltimo() {      // GET /ultimo
  if (!autorizado()) return;
  server.send(200, "text/plain", ultimoUID);
}

// ---------- Programa principal ----------
void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);   // começa travada

  SPI.begin();
  rfid.PCD_Init();
  rfid.PCD_SetAntennaGain(rfid.RxGain_max);

  prefs.begin("sistema", false);  // conta quantas vezes o ESP32 ligou
  numeroInicio = prefs.getInt("inicios", 0) + 1;
  prefs.putInt("inicios", numeroInicio);
  prefs.end();

  carregarCartoes();
  carregarLog();
  Serial.printf("%d cartoes e %d eventos carregados da memoria\n", totalCartoes, logQtd);
  registrar('S', "Sistema iniciado (inicio n. " + String(numeroInicio) + ")");

  // Wi-Fi: tenta por até 10 s. Se não conseguir, segue sem rede e tenta de novo no loop
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setHostname("fechadura");
  WiFi.begin(SSID, SENHA);
  Serial.print("Conectando ao Wi-Fi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) { delay(250); Serial.print("."); }
  Serial.println();
  ultimaTentativaWiFi = millis();

  configTime(-3 * 3600, 0, "pool.ntp.org", "a.st1.ntp.br");   // horário de Brasília

  const char* cabecalhos[] = {"Authorization"};
  server.collectHeaders(cabecalhos, 1);
  server.on("/",           HTTP_GET,  paginaInicial);
  server.on("/status",     HTTP_GET,  rotaStatus);
  server.on("/abrir",      HTTP_POST, rotaAbrir);
  server.on("/cadastrar",  HTTP_POST, rotaCadastrar);
  server.on("/apagar",     HTTP_POST, rotaApagar);
  server.on("/limpar-log", HTTP_POST, rotaLimparLog);
  server.on("/ultimo",     HTTP_GET,  rotaUltimo);
  server.on("/log",        HTTP_GET,  rotaLog);
  server.begin();
}

void loop() {
  server.handleClient();
  lerCartao();
  checarLeitor();
  checarWiFi();

  // Trava de novo depois do tempo, sem travar o servidor com delay()
  if (portaAberta && millis() - abriuEm >= TEMPO_ABERTA) {
    digitalWrite(RELAY_PIN, LOW);
    portaAberta = false;
    fechouEm = millis();
    leitorReiniciado = false;   // reinicia o RC522 300 ms depois (ver checarLeitor)
  }
}

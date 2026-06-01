#include <SoftwareSerial.h>

// ===== A7680C UART (TDMAKER) =====
// TX A7680C -> D4 (GPIO4), RX A7680C -> D3 (GPIO5)
SoftwareSerial sim(4, 5);  // RX=GPIO4, TX=GPIO5
#define SIM_BUF_SIZE 512

// ===== DFPlayer Mini =====
// Wemos D7 (GPIO13) -> [1k] -> DFPlayer RX
// DFPlayer BUSY -> Wemos D5 (GPIO14)
SoftwareSerial dfp(-1, 13);   // chi gui (TX only)
#define DFP_BUSY_PIN 14       // LOW = dang phat, HIGH = ranh

// ===== File ID tren the SD (/mp3/00xx.mp3) =====
#define F_KHONG  1
#define F_MOT    2
#define F_HAI    3
#define F_BA     4
#define F_BON    5
#define F_NAM    6
#define F_SAU    7
#define F_BAY    8
#define F_TAM    9
#define F_CHIN   10
#define F_MUOI   11
#define F_TRAM   12
#define F_NGHIN  13
#define F_TRIEU  14
#define F_TY     15
#define F_DONG   16
#define F_LINH   17
#define F_MOT_C  18  // "mot" cuoi - mot
#define F_LAM    19  // 5 cuoi sau muoi
#define F_TU     20  // 4 sau muoi
#define F_BNDC   21  // "ban nhan duoc"

// Bang chu so 0-9 -> file ID dau dong/giua
const uint8_t digitFile[10] = {
  F_KHONG, F_MOT, F_HAI, F_BA, F_BON, F_NAM, F_SAU, F_BAY, F_TAM, F_CHIN
};

#define BUSY_START_TIMEOUT 300   // ms cho DFPlayer bat dau phat (BUSY xuong LOW)
#define BUSY_END_TIMEOUT  4000   // toi da cho 1 file phat xong
#define INTER_WORD_GAP    0      // noi lien tuc

// ===== Helper SIM =====
bool waitResponse(const char* expected, unsigned long timeout = 5000) {
  String buf = "";
  unsigned long t = millis();
  while (millis() - t < timeout) {
    while (sim.available()) {
      char c = sim.read();
      buf += c;
      Serial.write(c);
      if (buf.indexOf(expected) >= 0) return true;
      if (buf.indexOf("ERROR") >= 0) return false;
    }
  }
  return false;
}

void sendAT(const char* cmd) {
  Serial.print(">> "); Serial.println(cmd);
  sim.println(cmd);
}

// ===== DFPlayer =====
void dfpCmd(uint8_t cmd, uint16_t param) {
  uint8_t buf[10];
  buf[0] = 0x7E; buf[1] = 0xFF; buf[2] = 0x06;
  buf[3] = cmd;  buf[4] = 0x00;
  buf[5] = (param >> 8) & 0xFF;
  buf[6] = param & 0xFF;
  uint16_t sum = 0;
  for (int i = 1; i <= 6; i++) sum += buf[i];
  uint16_t chk = 0 - sum;
  buf[7] = (chk >> 8) & 0xFF;
  buf[8] = chk & 0xFF;
  buf[9] = 0xEF;
  for (int i = 0; i < 10; i++) dfp.write(buf[i]);
}

void dfpPlayFile(uint16_t id) {
  Serial.print("[PLAY "); Serial.print(id); Serial.print("] ");
  dfpCmd(0x12, id);

  unsigned long wait = (id == F_BNDC) ? 1200 : 1050;
  delay(wait);
  Serial.print("wait "); Serial.print(wait); Serial.println("ms");
}

void dfpSetVolume(uint8_t vol) { dfpCmd(0x06, vol); delay(200); }
void dfpReset() { dfpCmd(0x0C, 0); delay(3000); }

// ===== Doc so tien tieng Viet =====
// Doc 1 nhom 3 chu so (0-999)
// isFirstGroup: true neu day la nhom dau (cao nhat) -> bo qua "khong tram"
void speakGroup3(int n, bool isFirstGroup) {
  int tr = n / 100;
  int ch = (n / 10) % 10;
  int dv = n % 10;

  if (tr > 0) {
    dfpPlayFile(digitFile[tr]);
    dfpPlayFile(F_TRAM);
  } else if (!isFirstGroup && (ch > 0 || dv > 0)) {
    // Nhom giua hoac cuoi co so nhung khong co tram -> "khong tram"
    dfpPlayFile(F_KHONG);
    dfpPlayFile(F_TRAM);
  }

  if (ch == 0) {
    if (dv > 0 && (tr > 0 || !isFirstGroup)) {
      dfpPlayFile(F_LINH);
      dfpPlayFile(digitFile[dv]);
    } else if (dv > 0) {
      dfpPlayFile(digitFile[dv]);
    }
  } else if (ch == 1) {
    dfpPlayFile(F_MUOI);
    if (dv == 5)      dfpPlayFile(F_LAM);
    else if (dv > 0)  dfpPlayFile(digitFile[dv]);
  } else {
    dfpPlayFile(digitFile[ch]);
    dfpPlayFile(F_MUOI);
    if (dv == 1)      dfpPlayFile(F_MOT_C);
    else if (dv == 4) dfpPlayFile(F_TU);
    else if (dv == 5) dfpPlayFile(F_LAM);
    else if (dv > 0)  dfpPlayFile(digitFile[dv]);
  }
}

// Doc so tu 0 den 999,999,999,999
void speakNumber(unsigned long n) {
  if (n == 0) { dfpPlayFile(F_KHONG); return; }

  unsigned long ty   = n / 1000000000UL;
  unsigned long trieu= (n / 1000000UL) % 1000UL;
  unsigned long nghin= (n / 1000UL) % 1000UL;
  unsigned long dv   = n % 1000UL;

  bool started = false;
  if (ty > 0) {
    speakGroup3(ty, true); dfpPlayFile(F_TY); started = true;
  }
  if (trieu > 0 || (started && (nghin > 0 || dv > 0))) {
    speakGroup3(trieu, !started); dfpPlayFile(F_TRIEU); started = true;
  }
  if (nghin > 0 || (started && dv > 0)) {
    speakGroup3(nghin, !started); dfpPlayFile(F_NGHIN); started = true;
  }
  if (dv > 0) {
    speakGroup3(dv, !started);
  }
}

void speakAmount(unsigned long amount) {
  Serial.print(">>> DOC SO: "); Serial.println(amount);
  dfpPlayFile(F_BNDC);     // "ban nhan duoc"
  delay(300);
  speakNumber(amount);
  dfpPlayFile(F_DONG);     // "dong"
}

// Tach so tien tu noi dung SMS: tim chuoi so dai nhat (bo qua dau , va .)
unsigned long parseAmount(const String& body) {
  unsigned long best = 0;
  unsigned long cur = 0;
  bool inNum = false;
  for (unsigned int i = 0; i < body.length(); i++) {
    char c = body.charAt(i);
    if (c >= '0' && c <= '9') {
      cur = cur * 10 + (c - '0');
      inNum = true;
    } else if ((c == ',' || c == '.' || c == ' ') && inNum) {
      // Bo qua dau ngan cach trong so
      continue;
    } else {
      if (inNum && cur > best) best = cur;
      cur = 0;
      inNum = false;
    }
  }
  if (inNum && cur > best) best = cur;
  return best;
}

// ===== Khoi tao module =====
void powerOn() {
  pinMode(12, INPUT);   // NET pin
  delay(100);
}

bool initModule() {
  for (int i = 0; i < 5; i++) {
    sendAT("AT");
    if (waitResponse("OK", 2000)) break;
    Serial.println("Retry...");
    delay(1000);
    if (i == 4) return false;
  }
  sendAT("ATE0");        waitResponse("OK");
  sendAT("AT+CMEE=2");   waitResponse("OK");
  sendAT("AT+CPIN?");
  if (!waitResponse("READY", 5000)) { Serial.println("SIM NOT READY"); return false; }
  sendAT("AT+CSQ");      waitResponse("OK");
  sendAT("AT+CREG?");    waitResponse("OK");
  sendAT("AT+COPS?");    waitResponse("OK");
  return true;
}

void sendSMS(const char* number, const char* message) {
  sendAT("AT+CMGF=1"); waitResponse("OK");
  String cmd = "AT+CMGS=\""; cmd += number; cmd += "\"";
  sim.println(cmd); Serial.println(cmd);
  if (!waitResponse(">", 5000)) { Serial.println("Khong nhan >"); return; }
  sim.print(message);
  sim.write(26);
  Serial.println("[Dang gui SMS...]");
  if (waitResponse("OK", 15000)) Serial.println("[OK]");
  else                            Serial.println("[FAIL]");
}

void checkSMS() {
  sendAT("AT+CMGF=1"); waitResponse("OK");
  sendAT("AT+CMGL=\"ALL\""); waitResponse("OK", 5000);
}

// Doc va xoa SMS, va doc so tien neu co
void readAndDeleteSMS(int idx) {
  Serial.println();
  Serial.print("=== SMS MOI tai "); Serial.print(idx); Serial.println(" ===");

  String cmd = "AT+CMGR="; cmd += idx;
  sim.println(cmd);

  String buf = "";
  unsigned long t = millis();
  while (millis() - t < 5000) {
    while (sim.available()) {
      char c = sim.read();
      buf += c;
      if (buf.endsWith("OK\r\n") || buf.endsWith("ERROR\r\n")) goto done;
    }
  }
done:
  int hdrStart = buf.indexOf("+CMGR:");
  if (hdrStart >= 0) {
    int hdrEnd = buf.indexOf('\n', hdrStart);
    String header = buf.substring(hdrStart, hdrEnd);
    int bodyEnd = buf.indexOf("\r\n", hdrEnd + 1);
    String body = buf.substring(hdrEnd + 1, bodyEnd);
    body.trim();

    int q3 = header.indexOf('"', header.indexOf('"', header.indexOf('"', 7) + 1) + 1);
    int q4 = header.indexOf('"', q3 + 1);
    String sender = (q3 > 0) ? header.substring(q3 + 1, q4) : "?";

    Serial.print("Tu : "); Serial.println(sender);
    Serial.print("ND : "); Serial.println(body);

    unsigned long amount = parseAmount(body);
    if (amount > 0) {
      speakAmount(amount);
    } else {
      Serial.println("Khong tim thay so tien trong tin");
    }
  } else {
    Serial.println("Khong doc duoc SMS");
  }
  Serial.println("=== HET ===");

  String del = "AT+CMGD="; del += idx;
  sim.println(del);
  delay(500);
  while (sim.available()) sim.read();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(12, INPUT);

  // === DFPlayer init ===
  pinMode(DFP_BUSY_PIN, INPUT_PULLUP);   // pullup phong khi chua noi
  dfp.begin(9600);
  delay(500);
  Serial.println("=== Init DFPlayer ===");
  dfpReset();
  dfpCmd(0x09, 2);    // chon SD
  delay(300);
  dfpSetVolume(25);
  delay(300);

  // === SIM init ===
  Serial.println("=== Init A7680C ===");
  sim.begin(115200, SWSERIAL_8N1, 4, 5, false, SIM_BUF_SIZE);
  delay(3000);

  bool synced = false;
  for (int i = 0; i < 10 && !synced; i++) {
    while (sim.available()) sim.read();
    sim.println("AT");
    delay(300);
    String r = "";
    while (sim.available()) r += (char)sim.read();
    if (r.indexOf("OK") >= 0) { synced = true; Serial.println("SYNC OK"); }
  }
  if (!synced) { Serial.println("!! SIM khong sync !!"); return; }

  if (initModule()) {
    sendAT("AT+CMGF=1");                    waitResponse("OK");
    sendAT("AT+CNMI=2,1,0,0,0");            waitResponse("OK");
    sendAT("AT+CPMS=\"SM\",\"SM\",\"SM\""); waitResponse("OK");
    Serial.println("=== SAN SANG ===");
    Serial.println("Lenh: CHECK / SEND:+84xxx:msg / TEST:so / Z / AT...");
  }
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "Z") {
      sim.write(26);
      Serial.println("[Ctrl+Z]");
    } else if (cmd == "CHECK") {
      checkSMS();
    } else if (cmd.startsWith("TEST:")) {
      // TEST:50000 -> doc thu "ban nhan duoc 50000 dong"
      unsigned long n = cmd.substring(5).toInt();
      speakAmount(n);
    } else if (cmd.startsWith("SEND:")) {
      int sep = cmd.indexOf(':', 5);
      if (sep > 0) {
        String num = cmd.substring(5, sep);
        String msg = cmd.substring(sep + 1);
        sendSMS(num.c_str(), msg.c_str());
      }
    } else if (cmd.startsWith("PF:")) {
      // Phat 1 file rieng le de test (vd: PF:11)
      int n = cmd.substring(3).toInt();
      Serial.print("Play file "); Serial.println(n);
      dfpCmd(0x12, n);
    } else if (cmd == "B") {
      // Debug BUSY: phat file 21 va in trang thai BUSY moi 100ms trong 3s
      Serial.println("[BUSY test - phat file 21, in trang thai 3s]");
      dfpCmd(0x12, 21);
      for (int i = 0; i < 30; i++) {
        Serial.print("t="); Serial.print(i*100);
        Serial.print("ms BUSY=");
        Serial.println(digitalRead(DFP_BUSY_PIN) ? "HIGH" : "LOW");
        delay(100);
      }
    } else if (cmd.startsWith("VOL:")) {
      int v = cmd.substring(4).toInt();
      dfpSetVolume(v);
      Serial.print("[VOL="); Serial.print(v); Serial.println("]");
    } else {
      sim.println(cmd);
    }
  }

  static String lineBuf = "";
  while (sim.available()) {
    char c = sim.read();
    Serial.write(c);
    lineBuf += c;
    if (c == '\n') {
      int p = lineBuf.indexOf("+CMTI:");
      if (p >= 0) {
        int comma = lineBuf.indexOf(',', p);
        if (comma > 0) {
          int idx = lineBuf.substring(comma + 1).toInt();
          if (idx > 0) readAndDeleteSMS(idx);
        }
      }
      lineBuf = "";
    }
    if (lineBuf.length() > 200) lineBuf = "";
  }
}

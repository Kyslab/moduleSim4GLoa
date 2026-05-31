#include <SoftwareSerial.h>

// TDMAKER A7680C: TX->D2(GPIO4), RX->D1(GPIO5), PEN->D5(GPIO14), NET->D6(GPIO12)
SoftwareSerial sim(4, 5);  // RX=GPIO4(D2), TX=GPIO5(D1)
#define SIM_BUF_SIZE 512

#define PEN_PIN  14   // Power Enable: LOW = bat module
#define NET_PIN  12   // Network status (optional)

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

void powerOn() {
  Serial.println("Bat A7680C qua PEN...");
  pinMode(PEN_PIN, OUTPUT);
  pinMode(NET_PIN, INPUT);
  // Thu PEN=LOW truoc
  digitalWrite(PEN_PIN, LOW);
  delay(1000);
  Serial.println("Cho module khoi dong (10 giay)...");
  delay(10000);
}

bool initModule() {
  // Thu ket noi nhieu lan (module co the chua san sang ngay)
  for (int i = 0; i < 5; i++) {
    sendAT("AT");
    if (waitResponse("OK", 2000)) break;
    Serial.println("Retry...");
    delay(1000);
    if (i == 4) return false;
  }

  sendAT("ATE0");           // Tat echo
  waitResponse("OK");

  sendAT("AT+CMEE=2");      // Bao loi chi tiet (text)
  waitResponse("OK");

  sendAT("AT+CPIN?");       // Kiem tra SIM
  if (!waitResponse("READY", 5000)) {
    Serial.println("SIM chua san sang hoac khong co SIM!");
    return false;
  }

  sendAT("AT+CSQ");         // Cuong do tin hieu (0-31, 99=khong co)
  waitResponse("OK");

  sendAT("AT+CREG?");       // Trang thai dang ky mang (1 hoac 5 = OK)
  waitResponse("OK");

  sendAT("AT+COPS?");       // Ten nha mang
  waitResponse("OK");

  return true;
}

void sendSMS(const char* number, const char* message) {
  sendAT("AT+CMGF=1");
  waitResponse("OK");

  String cmd = "AT+CMGS=\"";
  cmd += number;
  cmd += "\"";
  sim.println(cmd);
  Serial.println(cmd);

  if (!waitResponse(">", 5000)) {
    Serial.println("Khong nhan duoc dau nhac >");
    return;
  }

  sim.print(message);
  sim.write(26);   // Ctrl+Z de gui
  Serial.println("[Dang gui SMS...]");
  if (waitResponse("OK", 15000)) {
    Serial.println("[GUI SMS THANH CONG]");
  } else {
    Serial.println("[GUI SMS THAT BAI]");
  }
}

void checkSMS() {
  sendAT("AT+CMGF=1");
  waitResponse("OK");
  sendAT("AT+CMGL=\"ALL\"");
  waitResponse("OK", 5000);
}

void deleteSMS(int index) {
  String cmd = "AT+CMGD=";
  cmd += index;
  sendAT(cmd.c_str());
  waitResponse("OK");
}

void setup() {
  Serial.begin(115200);
  delay(500);

  // Khong dieu khien PEN - module da bat san (den NET nhay)
  pinMode(NET_PIN, INPUT);

  Serial.println("Cho module san sang...");
  sim.begin(115200, SWSERIAL_8N1, 4, 5, false, SIM_BUF_SIZE);
  delay(3000);  // Module gui *ATREADY khi san sang

  // Sync autobaud
  bool synced = false;
  Serial.println("=== Sync 115200 ===");
  for (int i = 0; i < 10 && !synced; i++) {
    while (sim.available()) sim.read();  // flush
    sim.println("AT");
    delay(300);
    String r = "";
    while (sim.available()) r += (char)sim.read();
    if (r.length() > 0) {
      Serial.print("<< ["); Serial.print(r); Serial.println("]");
      if (r.indexOf("OK") >= 0) {
        Serial.println(">>> SYNC OK <<<");
        synced = true;
      }
    }
  }
  if (!synced) {
    Serial.println("!!! Khong sync duoc !!!");
    return;
  }

  Serial.println("=== TDMAKER A7680C SMS Controller ===");

  if (initModule()) {
    // Cau hinh nhan SMS tu dong
    sendAT("AT+CMGF=1");                        // Text mode
    waitResponse("OK");
    sendAT("AT+CNMI=2,1,0,0,0");                // Bao +CMTI khi co SMS moi
    waitResponse("OK");
    sendAT("AT+CPMS=\"SM\",\"SM\",\"SM\"");     // Luu o SIM
    waitResponse("OK");

    Serial.println("Module OK! San sang.");
    Serial.println("Lenh: CHECK / SEND:+84xxx:noi_dung / AT commands");
    Serial.println("Tu dong doc SMS moi khi co +CMTI");
  } else {
    Serial.println("Khoi dong that bai! Kiem tra day noi va nguon.");
  }
}

// Doc SMS o vi tri idx, in noi dung, roi xoa
void readAndDeleteSMS(int idx) {
  Serial.println();
  Serial.print("=== SMS MOI tai vi tri "); Serial.print(idx); Serial.println(" ===");

  String cmd = "AT+CMGR=";
  cmd += idx;
  sim.println(cmd);

  // Doc phan hoi - buffer line by line de tach header va noi dung
  String buf = "";
  unsigned long t = millis();
  while (millis() - t < 5000) {
    while (sim.available()) {
      char c = sim.read();
      buf += c;
      if (buf.endsWith("OK\r\n") || buf.endsWith("ERROR\r\n")) {
        goto done;
      }
    }
  }
done:
  // Parse: tim dong +CMGR: ... va noi dung sau dau \n
  int hdrStart = buf.indexOf("+CMGR:");
  if (hdrStart >= 0) {
    int hdrEnd = buf.indexOf('\n', hdrStart);
    String header = buf.substring(hdrStart, hdrEnd);
    int bodyEnd = buf.indexOf("\r\n", hdrEnd + 1);
    String body = buf.substring(hdrEnd + 1, bodyEnd);
    body.trim();

    // Header dang: "REC UNREAD","+84xxx","","ngay,gio"
    int q1 = header.indexOf('"', 7);
    int q2 = header.indexOf('"', q1 + 1);
    int q3 = header.indexOf('"', q2 + 1);
    int q4 = header.indexOf('"', q3 + 1);
    String sender = (q3 > 0 && q4 > q3) ? header.substring(q3 + 1, q4) : "?";

    Serial.print("Tu so : "); Serial.println(sender);
    Serial.print("Noi dung: "); Serial.println(body);
  } else {
    Serial.println("Khong doc duoc SMS:");
    Serial.println(buf);
  }
  Serial.println("=== HET ===");

  // Xoa de tranh day SIM
  String del = "AT+CMGD=";
  del += idx;
  sim.println(del);
  delay(500);
  while (sim.available()) sim.read();
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd == "Z") {
      sim.write(26);   // Gui Ctrl+Z (ket thuc nhap SMS)
      Serial.println("[Da gui Ctrl+Z]");
    } else if (cmd == "CHECK") {
      checkSMS();
    } else if (cmd.startsWith("SEND:")) {
      // Format: SEND:+84xxxxxxxxx:noi dung tin nhan
      int sep = cmd.indexOf(':', 5);
      if (sep > 0) {
        String num = cmd.substring(5, sep);
        String msg = cmd.substring(sep + 1);
        sendSMS(num.c_str(), msg.c_str());
      }
    } else {
      sim.println(cmd);  // Gui AT command truc tiep
    }
  }
  // Buffer dong de phat hien +CMTI: "SM",N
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
          if (idx > 0) {
            readAndDeleteSMS(idx);
          }
        }
      }
      lineBuf = "";
      if (lineBuf.length() > 200) lineBuf = "";  // safety
    }
  }
}

#include <WiFi.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <ESPTunnel.h>
#include <LittleFS.h>

// ====== إعدادات النفق (عدّلها بقيمك) ======
#define TUNNEL_DOMAIN "your-subdomain.device-tunnel.top" // النطاق الذي حصلت عليه
#define TUNNEL_SECRET "ضع_المفتاح_السري_هنا"             // المفتاح من خدمة النفق
#define APP_NAME      "ac-light"                          // اسم الجهاز للتوجيه

// ====== إعدادات الريلاي ======
const int RELAY_PIN = 23;
const bool RELAY_ACTIVE_LOW = false; // غيّرها إلى true إذا كان الريلاي فعالاً عند LOW

WebServer server(80);

bool lightState = false;

// ====== دوال مساعدة ======
void setRelay(bool on) {
  lightState = on;
  bool pinLevel = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(RELAY_PIN, pinLevel ? HIGH : LOW);
  Serial.printf("Light: %s\n", on ? "ON" : "OFF");
}

// تقديم ملف من LittleFS
bool serveFile(const char* path, const char* mime) {
  if (!LittleFS.exists(path)) return false;
  File file = LittleFS.open(path, "r");
  server.streamFile(file, mime);
  file.close();
  return true;
}

// صفحة التحكم الرئيسية (HTML مدمج)
String controlPage() {
  return R"rawliteral(
<!DOCTYPE html>
<html dir="rtl">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>تحكم الإضاءة</title>
<link rel="manifest" href="/manifest.json">
<meta name="theme-color" content="#111111">
<style>
  body{font-family:Arial;text-align:center;background:#111;color:#fff;padding:40px 20px}
  h1{margin-bottom:40px}
  .switch{position:relative;display:inline-block;width:120px;height:60px}
  .switch input{opacity:0;width:0;height:0}
  .slider{position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;
    background:#555;border-radius:60px;transition:.3s}
  .slider:before{position:absolute;content:"";height:46px;width:46px;left:7px;bottom:7px;
    background:#fff;border-radius:50%;transition:.3s}
  input:checked + .slider{background:#0c8}
  input:checked + .slider:before{transform:translateX(60px)}
  .state{margin-top:25px;font-size:24px;color:#aaa}
</style>
</head>
<body>
  <h1>تحكم في لمبة الإضاءة</h1>
  <label class="switch">
    <input type="checkbox" id="sw" onchange="toggleLight()">
    <span class="slider"></span>
  </label>
  <div class="state" id="state">مطفية</div>
<script>
const sw = document.getElementById('sw');
const stateTxt = document.getElementById('state');

function toggleLight(){
  fetch('toggle?state=' + (sw.checked ? '1' : '0'));
  stateTxt.innerText = sw.checked ? 'مضيئة' : 'مطفية';
}

window.onload = function() {
  fetch('state')
    .then(r => r.text())
    .then(s => {
      const on = s === '1';
      sw.checked = on;
      stateTxt.innerText = on ? 'مضيئة' : 'مطفية';
    });
};

if ('serviceWorker' in navigator) {
  navigator.serviceWorker.register('/sw.js');
}
</script>
</body>
</html>
)rawliteral";
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  setRelay(false);

  // تهيئة LittleFS
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS Mount Failed");
  }

  // ====== الاتصال بالواي فاي عبر WiFiManager ======
  WiFiManager wifiManager;
  // (اختياري) تخصيص اسم وباسورد شبكة الإعداد المؤقتة
  // wifiManager.autoConnect("ESP32-Setup", "12345678");
  
  if (!wifiManager.autoConnect("ESP32-Setup")) {
    Serial.println("فشل الاتصال وإعادة التشغيل...");
    ESP.restart();
  }
  Serial.print("متصل بالواي فاي. IP: ");
  Serial.println(WiFi.localIP());

  // ====== بدء النفق (اختياري: علّق السطر إذا لم تكن تريد التحكم عن بعد) ======
  // startPublicTunnel(TUNNEL_DOMAIN, APP_NAME, TUNNEL_SECRET);
  // Serial.println("Tunnel started.");

  // ====== مسارات الخادم ======
  server.on("/", []() {
    server.send(200, "text/html", controlPage());
  });

  server.on("/toggle", []() {
    if (server.hasArg("state")) {
      setRelay(server.arg("state") == "1");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/state", []() {
    server.send(200, "text/plain", lightState ? "1" : "0");
  });

  // تقديم ملفات PWA
  server.on("/manifest.json", []() {
    if (!serveFile("/manifest.json", "application/manifest+json")) {
      server.send(404, "text/plain", "Not found");
    }
  });

  server.on("/sw.js", []() {
    if (!serveFile("/sw.js", "application/javascript")) {
      server.send(404, "text/plain", "Not found");
    }
  });

  server.on("/icons/icon-192.png", []() {
    if (!serveFile("/icons/icon-192.png", "image/png")) {
      server.send(404, "text/plain", "Not found");
    }
  });

  server.on("/icons/icon-512.png", []() {
    if (!serveFile("/icons/icon-512.png", "image/png")) {
      server.send(404, "text/plain", "Not found");
    }
  });

  // مسار لإعادة تعيين إعدادات الواي فاي (للدخول لوضع AP من جديد)
  server.on("/resetwifi", []() {
    WiFi.disconnect(true);
    delay(1000);
    server.send(200, "text/plain", "Restarting...");
    delay(500);
    ESP.restart();
  });

  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();
  // tunnelLoop(); // استدعِها فقط إذا كانت المكتبة تتطلب ذلك (راجع أمثلة ESPTunnel)
}

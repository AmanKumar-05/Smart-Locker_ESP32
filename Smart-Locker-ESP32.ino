#include <ESP32Servo.h>
#include <SPI.h>
#include <MFRC522.h>
#include <LiquidCrystal.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>

// -------------------- PIN MAP --------------------
#define RFID_SS   5
#define RFID_RST  22
MFRC522 mfrc522(RFID_SS, RFID_RST); 

#define LDR_PIN   35
#define SERVO_PIN 33
#define BUZZER_PIN 26
#define BUTTON_PIN 21

#define RED_LED   12
#define GREEN_LED 2
#define WHITE_LED 4

#define LCD_RS 25
#define LCD_EN 32
#define LCD_D4 13
#define LCD_D5 14
#define LCD_D6 15
#define LCD_D7 27
LiquidCrystal lcd(LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

// -------------------- RFID TAGS --------------------
const byte courierTag[]   = { 0xC3, 0xDA, 0x07, 0x04 };
const byte recipientTag[] = { 0xE1, 0x62, 0xE7, 0x00 };
const byte TAG_LEN = 4;

// -------------------- Parameters --------------------
const unsigned long TAP_TIMEOUT = 5UL*60UL*1000UL;
const unsigned long SERVO_OPEN_DURATION = 10000UL;
const int SPIKE_THRESHOLD = 500;
const unsigned long BUTTON_DEBOUNCE_MS = 50;
const unsigned long LED_ANIM_INTERVAL = 100UL;

// -------------------- State --------------------
Servo lockerServo;
int baselineLDR = 0, prevLDR = 0;

byte courierState = 0; // 0=idle,1=open,2=closed
unsigned long courierTapTime = 0;

bool recipientUnlocked = false;
unsigned long recipientUnlockTime = 0;

bool manualState = false;
bool lastButtonRaw = HIGH;
unsigned long lastButtonDebounce = 0;

bool tamperActive = false;
bool isOpen = false;

// LED animation
unsigned long ledAnimLast = 0;
int ledAnimStep = 0;
bool ledAnimActive = false;

// Buzzer
unsigned long buzzerEnd = 0;

// Servo auto-close
unsigned long servoCloseTime = 0;

// WiFi & Telegram
const char* ssid = "iPhone_15_Plus";
const char* password = "your_wifi_password_here";
#define BOTtoken "YOUR_TELEGRAM_BOT_TOKEN"
#define CHAT_ID "YOUR_TELEGRAM_CHAT_ID"

WiFiClientSecure client;
UniversalTelegramBot bot(BOTtoken, client);
unsigned long lastTelegramPoll = 0;
long telegramOffset = 0;

// -------------------- Helpers --------------------
void beep(unsigned long dur){
  tone(BUZZER_PIN,2000);
  buzzerEnd = millis() + dur;
}
void handleBuzzer(){
  if(buzzerEnd && millis()>=buzzerEnd){
    noTone(BUZZER_PIN);
    buzzerEnd = 0;
  }
}

bool compareUID(const byte *a, const byte *b, byte len){
  for(byte i=0;i<len;i++) if(a[i]!=b[i]) return false;
  return true;
}

void showStatus(const char *line1, const char *line2){
  lcd.clear();
  lcd.setCursor(0,0); lcd.print(line1);
  lcd.setCursor(0,1); lcd.print(line2);
}

void allLEDs(bool state){
  digitalWrite(RED_LED,state?HIGH:LOW);
  digitalWrite(GREEN_LED,state?HIGH:LOW);
  digitalWrite(WHITE_LED,state?HIGH:LOW);
}

void sendTelegram(const String &msg){
  bot.sendMessage(CHAT_ID,msg.c_str(),"");
}

void openLocker(bool notify=true){
  lockerServo.write(90);
  isOpen=true;
  servoCloseTime = millis() + SERVO_OPEN_DURATION;
  if(notify) Serial.println("Locker opened");
}

void closeLocker(bool notify=true){
  lockerServo.write(0);
  isOpen=false;
  servoCloseTime = 0;
  if(notify) Serial.println("Locker closed");
}

void startLEDAnimation(){ ledAnimActive=true; ledAnimLast=millis(); ledAnimStep=0; }
void handleLEDAnimation(){
  if(!ledAnimActive) return;
  if(millis()-ledAnimLast>LED_ANIM_INTERVAL){
    ledAnimLast=millis();
    switch(ledAnimStep%3){
      case 0: digitalWrite(RED_LED,HIGH); digitalWrite(GREEN_LED,LOW); digitalWrite(WHITE_LED,LOW); break;
      case 1: digitalWrite(RED_LED,LOW); digitalWrite(GREEN_LED,HIGH); digitalWrite(WHITE_LED,LOW); break;
      case 2: digitalWrite(RED_LED,LOW); digitalWrite(GREEN_LED,LOW); digitalWrite(WHITE_LED,HIGH); break;
    }
    ledAnimStep++;
    if(ledAnimStep>=6){ ledAnimActive=false; allLEDs(false); }
  }
}

// -------------------- Setup --------------------
void setup(){
  Serial.begin(115200);
  SPI.begin();
  mfrc522.PCD_Init();

  lockerServo.attach(SERVO_PIN);
  closeLocker(false);

  pinMode(BUTTON_PIN,INPUT_PULLUP);
  pinMode(RED_LED,OUTPUT);
  pinMode(GREEN_LED,OUTPUT);
  pinMode(WHITE_LED,OUTPUT);
  pinMode(BUZZER_PIN,OUTPUT);
  noTone(BUZZER_PIN);

  lcd.begin(16,2);
  showStatus("Locker Ready","System Active");

  long sum=0;
  for(int i=0;i<10;i++){ sum+=analogRead(LDR_PIN); delay(20); }
  baselineLDR=sum/10; prevLDR=baselineLDR;

  WiFi.begin(ssid,password);
  Serial.print("Connecting WiFi");
  unsigned long wifiStart=millis();
  while(WiFi.status()!=WL_CONNECTED && millis()-wifiStart<20000UL){ delay(300); Serial.print("."); }
  if(WiFi.status()==WL_CONNECTED){ Serial.println("\nWiFi connected."); client.setInsecure(); sendTelegram("🤖 Smart Locker online!"); }
  else Serial.println("\nWiFi connection failed.");
}

// -------------------- Telegram --------------------
void handleTelegram(){
  if(millis()-lastTelegramPoll<1000UL) return;
  lastTelegramPoll=millis();
  if(WiFi.status()!=WL_CONNECTED){ WiFi.reconnect(); return; }

  int numNew=bot.getUpdates(telegramOffset+1);
  if(numNew>0){
    for(int i=0;i<numNew;i++){
      String chat_id=String(bot.messages[i].chat_id);
      String text=bot.messages[i].text;
      long update_id=bot.messages[i].update_id;
      telegramOffset=update_id;

      if(text=="/start") bot.sendMessage(chat_id,"🤖 Smart Locker Bot Active. Use /status /unlock /lock /reset","");
      else if(text=="/status"){ 
        String st=(isOpen?"Unlocked":"Locked"); 
        String t="Locker: "+st; 
        if(tamperActive) t+="\n⚠️ Tamper Active"; 
        bot.sendMessage(chat_id,t,""); 
      }
      else if(text=="/unlock"){ manualState=true; openLocker(true); startLEDAnimation(); beep(150); showStatus("Remote Unlock","Executed"); sendTelegram("🔓 Locker remotely unlocked"); }
      else if(text=="/lock"){ manualState=false; closeLocker(true); allLEDs(false); beep(100); showStatus("Remote Lock","Executed"); sendTelegram("🔒 Locker remotely locked"); }
      else if(text=="/reset"){ tamperActive=false; noTone(BUZZER_PIN); digitalWrite(RED_LED,LOW); showStatus("Locker Ready","System Active"); sendTelegram("⚙️ Tamper reset via Telegram"); }
      else bot.sendMessage(chat_id,"Unknown command. /status /unlock /lock /reset","");
    }
  }
}

// -------------------- Button --------------------
void handleButton(){
  bool raw=digitalRead(BUTTON_PIN);
  if(raw!=lastButtonRaw) lastButtonDebounce=millis();
  if((millis()-lastButtonDebounce)>BUTTON_DEBOUNCE_MS){
    if(raw==LOW && lastButtonRaw==LOW){
      if(tamperActive){ tamperActive=false; noTone(BUZZER_PIN); digitalWrite(RED_LED,LOW); showStatus("Locker Ready","System Active"); sendTelegram("⚙️ Tamper cleared via button"); lastButtonDebounce=millis(); }
      else{
        manualState=!manualState;
        if(manualState){ openLocker(true); allLEDs(true); beep(150); showStatus("Welcome Sir","Pick Order"); startLEDAnimation(); sendTelegram("🔓 Locker unlocked manually"); }
        else { closeLocker(true); allLEDs(false); beep(100); showStatus("Locker Ready","System Active"); sendTelegram("🔒 Locker locked manually"); }
        lastButtonDebounce=millis();
      }
    }
  }
  lastButtonRaw = raw;
}

// -------------------- Main Loop --------------------
void loop(){
  handleTelegram();
  handleButton();
  handleLEDAnimation();
  handleBuzzer();

  unsigned long now=millis();

  // RFID Handling
  if(mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()){
    byte scannedUID[TAG_LEN];
    for(byte i=0;i<mfrc522.uid.size && i<TAG_LEN;i++) scannedUID[i]=mfrc522.uid.uidByte[i];

    // Courier Tap
    if(compareUID(scannedUID,courierTag,TAG_LEN)){
      if(courierState==0){ 
        openLocker(true); courierState=1; courierTapTime=now; 
        allLEDs(true); beep(150); showStatus("Tap again","to lock"); sendTelegram("📦 Courier tapped 1: Locker unlocked"); startLEDAnimation();
      }
      else if(courierState==1){ 
        closeLocker(true); courierState=2;
        allLEDs(true); beep(150); showStatus("Secured","Waiting to Receive"); sendTelegram("🔒 Courier tapped 2: Locker secured"); startLEDAnimation();
      }
      else beep(100);
    }

    // Recipient Tap
    else if(compareUID(scannedUID,recipientTag,TAG_LEN)){
      if(courierState==2 && now-courierTapTime<=TAP_TIMEOUT){
        recipientUnlocked=true; recipientUnlockTime=now; openLocker(true); beep(200); digitalWrite(GREEN_LED,HIGH); showStatus("Recipient Open","Access Granted"); sendTelegram("✅ Recipient accessed locker"); startLEDAnimation();
      } else { beep(150); showStatus("Access Denied","Invalid/Timeout"); }
    }
    else { beep(120); showStatus("Invalid Tag","Access Denied"); }

    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();
  }

  // LDR Tamper
  int curLDR = analogRead(LDR_PIN);
  int diff = abs(curLDR-prevLDR);
  baselineLDR = (baselineLDR*199 + curLDR)/200;
  prevLDR = curLDR;
  if(!isOpen && diff>SPIKE_THRESHOLD) tamperActive=true;
  if(tamperActive){
    digitalWrite(RED_LED,HIGH); tone(BUZZER_PIN,2000);
    showStatus("TAMPER ALERT!","Check Locker!");
  } else if(!manualState && !recipientUnlocked){ digitalWrite(RED_LED,LOW); if(buzzerEnd==0) noTone(BUZZER_PIN); }

  // Auto-close recipient locker
  if(recipientUnlocked && now-recipientUnlockTime>=SERVO_OPEN_DURATION){
    closeLocker(true); digitalWrite(GREEN_LED,LOW); recipientUnlocked=false; courierState=0;
    showStatus("Locker Ready","System Active");
  }

  // Reset courier session if timeout
  if(courierState==2 && now-courierTapTime>TAP_TIMEOUT){
    courierState=0;
    Serial.println("Courier session timeout, reset");
  }
}

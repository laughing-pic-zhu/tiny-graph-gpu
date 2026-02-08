// AT28C256 programmer sketch for ATmega328 (Arduino Uno/Nano)

#include <SPI.h>

const int LATCH_PIN = 10;
const int DIR_PIN = A0;
const int TRANS_OE_PIN = A1;
const int EEP_CE = A2;
const int EEP_OE = A3;
const int EEP_WE = A4;
const int DATA_PINS[8] = {2,3,4,5,6,7,8,9};

const unsigned long WRITE_TIMEOUT_MS = 50;
const int BLOCK_SIZE = 256;

void setup() {
  Serial.begin(115200);
  
  pinMode(LATCH_PIN, OUTPUT);
  digitalWrite(LATCH_PIN, LOW);

  pinMode(DIR_PIN, OUTPUT);
  pinMode(TRANS_OE_PIN, OUTPUT);
  
  // 初始状态：禁用245
  digitalWrite(TRANS_OE_PIN, HIGH);
  digitalWrite(DIR_PIN, LOW);

  pinMode(EEP_CE, OUTPUT);
  pinMode(EEP_OE, OUTPUT);
  pinMode(EEP_WE, OUTPUT);
  digitalWrite(EEP_CE, HIGH);
  digitalWrite(EEP_OE, HIGH);
  digitalWrite(EEP_WE, HIGH);

  for (int i=0; i<8; i++) {
    pinMode(DATA_PINS[i], OUTPUT);
    digitalWrite(DATA_PINS[i], LOW);
  }

  SPI.begin();
  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));

  Serial.println("READY");
}

void loop() {
  if (Serial.available()) {
    int c = Serial.peek();
    if (c == 'W') {
      Serial.read();
      uint32_t len = readUInt32FromSerial();
      if (len == 0 || len > 32768) {  // AT28C256 max 32KB
        Serial.println("ERR length");
        return;
      }
      Serial.print("SIZ=");
      Serial.println(len);
      bool ok = receiveAndProgram(len);
      if (ok) Serial.println("OK");
      else Serial.println("ERROR");
    }
  }
}

uint32_t readUInt32FromSerial() {
  uint32_t v = 0;
  unsigned long start = millis();
  while (Serial.available() < 4) {
    if (millis() - start > 5000) return 0;
    delay(1);
  }
  for (int i=0; i<4; i++) {
    int b = Serial.read();
    if (b < 0) return 0;
    v |= (uint32_t(b) << (8*i));
  }
  return v;
}

bool receiveAndProgram(uint32_t len) {
  uint32_t addr = 0;
  const unsigned long startTime = millis();
  uint8_t buf[BLOCK_SIZE];
  
  while (addr < len) {
    int toRead = (len - addr) >= BLOCK_SIZE ? BLOCK_SIZE : (len - addr);
    if (!readExactly(buf, toRead, 10000)) {
      Serial.println("ERR recv timeout");
      return false;
    }
    for (int i=0; i<toRead; i++) {
      uint8_t val = buf[i];
      bool ok = writeByteWithPoll((uint16_t)addr, val, WRITE_TIMEOUT_MS);
      if (!ok) {
        Serial.print("ERR @");
        Serial.println(addr);
        return false;
      }
      addr++;
    }
    Serial.print("P ");
    Serial.println(addr);
  }
  unsigned long dur = millis() - startTime;
  Serial.print("DONE time_ms=");
  Serial.println(dur);
  return true;
}

bool readExactly(uint8_t *buf, int len, unsigned long timeout_ms) {
  unsigned long start = millis();
  int got = 0;
  while (got < len) {
    if (Serial.available()) {
      int r = Serial.readBytes((char*)buf + got, len - got);
      if (r > 0) got += r;
    }
    if (millis() - start > timeout_ms) return false;
  }
  return true;
}

void shiftAddress(uint16_t addr) {
  uint8_t high = (addr >> 8) & 0x7F;  // AT28C256只有15位地址
  uint8_t low  = addr & 0xFF;
  digitalWrite(LATCH_PIN, LOW);
  SPI.transfer(high);
  SPI.transfer(low);
  digitalWrite(LATCH_PIN, HIGH);
  delayMicroseconds(1);
  digitalWrite(LATCH_PIN, LOW);
}

// 安全地将数据放到总线上
void putDataOnBus(uint8_t b) {
  digitalWrite(TRANS_OE_PIN, HIGH);  // 先禁用245，防止冲突
  digitalWrite(DIR_PIN, LOW);        // MCU -> EEPROM
  for (int i=0; i<8; i++) {
    pinMode(DATA_PINS[i], OUTPUT);
    digitalWrite(DATA_PINS[i], (b & (1<<i)) ? HIGH : LOW);
  }
  digitalWrite(TRANS_OE_PIN, LOW);   // 数据稳定后使能245
  delayMicroseconds(1);
}

// 安全地切换到读取模式
void prepareReadFromBus() {
  digitalWrite(TRANS_OE_PIN, HIGH);  // 先禁用245
  for (int i=0; i<8; i++) {
    pinMode(DATA_PINS[i], INPUT);    // MCU pins变输入
  }
  digitalWrite(DIR_PIN, HIGH);       // EEPROM -> MCU
  digitalWrite(TRANS_OE_PIN, LOW);   // 使能245
  delayMicroseconds(1);
}

// 安全地恢复到输出模式
void releaseBus() {
  digitalWrite(TRANS_OE_PIN, HIGH);  // 禁用245
  digitalWrite(DIR_PIN, LOW);
  for (int i=0; i<8; i++) {
    pinMode(DATA_PINS[i], OUTPUT);
    digitalWrite(DATA_PINS[i], LOW);
  }
}

uint8_t readByteFromEE(uint16_t addr) {
  shiftAddress(addr);
  prepareReadFromBus();
  
  digitalWrite(EEP_CE, LOW);
  digitalWrite(EEP_OE, LOW);
  delayMicroseconds(1);
  
  uint8_t v = 0;
  for (int i=0; i<8; i++) {
    if (digitalRead(DATA_PINS[i])) v |= (1<<i);
  }
  
  digitalWrite(EEP_OE, HIGH);
  digitalWrite(EEP_CE, HIGH);
  releaseBus();
  return v;
}

bool writeByteWithPoll(uint16_t addr, uint8_t val, unsigned long timeout_ms) {
  shiftAddress(addr);
  
  digitalWrite(EEP_OE, HIGH);
  putDataOnBus(val);
  
  // 写入脉冲
  digitalWrite(EEP_CE, LOW);
  digitalWrite(EEP_WE, LOW);
  delayMicroseconds(1);
  digitalWrite(EEP_WE, HIGH);
  digitalWrite(EEP_CE, HIGH);
  
  // 写入后释放总线，再进行轮询
  releaseBus();
  
  // 增加初始等待时间，AT28C256 写入周期为 3-10ms
  // 先等待至少5ms，然后再开始轮询，给 EEPROM 足够的写入时间
  delay(5);
  
  // Data polling - 简化版本
  // 根据 AT28C256 数据手册，在写入周期期间，读取会返回写入数据的补码（I/O7位）
  // 写入完成后，读取会返回真实数据
  unsigned long start = millis();
  while (millis() - start < timeout_ms) {
    uint8_t r = readByteFromEE(addr);
    // 如果读取的值完全匹配，写入完成
    if (r == val) return true;
    
    // 检查 I/O7 位（最高位）是否匹配，这是数据轮询的关键
    // 如果 I/O7 位匹配，说明写入可能已完成或接近完成
    if ((r & 0x80) == (val & 0x80)) {
      // I/O7 位匹配，再读取一次确认
      delayMicroseconds(50);
      uint8_t r2 = readByteFromEE(addr);
      if (r2 == val) return true;
    }
    
    delayMicroseconds(200);  // 增加轮询间隔，减少总线压力
  }
  return false;
}

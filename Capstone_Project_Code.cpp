/**
 * โปรแกรมควบคุมเครื่องชั่งน้ำหนักและระบบควบคุมมอเตอร์ (ESP32)
 * * ฟังก์ชันการทำงานหลัก:
 * 1. อ่านค่าน้ำหนักจาก Load Cell 3 ตัว (HX711) มารวมกัน
 * 2. แสดงผลน้ำหนักผ่านจอ 7-Segment (TM1637) โดยปัดเศษทศนิยมขึ้นเสมอ
 * 3. ควบคุมรีเลย์สำหรับเดินหน้า/ถอยหลัง โดยมีระบบตัดการทำงานเมื่อน้ำหนักเกินกำหนด
 * 4. ระบบแจ้งเตือนน้ำหนักเกิน (เสียง/ไฟ) และระบบแตรสัญญาณ
 */

 #include "HX711.h"              // ไลบรารีสำหรับเซ็นเซอร์โหลดเซลล์
 #include <TM1637Display.h>      // ไลบรารีสำหรับจอแสดงผล
 #include <math.h>               // ไลบรารีสำหรับฟังก์ชันคณิตศาสตร์ (ceil)
 
 // =============================================================
 // 1. การกำหนดขาเชื่อมต่ออุปกรณ์ (Pin Definitions)
 // =============================================================
 
 // ขาสำหรับจอแสดงผล TM1637
 #define CLK 18
 #define DIO 19
 
 // ขาสวิตช์ควบคุมทิศทาง (ต่อแบบ Active LOW: กดลงกราวด์)
 #define SW_FORWARD 17       // สวิตช์เดินหน้า
 #define SW_BACKWARD 16      // สวิตช์ถอยหลัง
 
 // ขารีเลย์ควบคุมมอเตอร์ (Active LOW: LOW=ทำงาน, HIGH=หยุด)
 #define RELAY_ON_OFF 22     // รีเลย์ตัวที่ 1: ตัด/ต่อ ไฟหลัก
 #define RELAY_SUB  23       // รีเลย์ตัวที่ 2: ควบคุมทิศทาง
 
 // ขาระบบสัญญาณเสียงและแจ้งเตือน
 #define HORN_BTN 15         // ปุ่มกดแตร
 #define PLAY_PIN_HORN 12    // ขาควบคุมเสียงแตร
 #define PLAY_PIN_WEIGHT 13  // ขาแจ้งเตือนเมื่อน้ำหนักเกิน
 
 // =============================================================
 // 2. การประกาศอ็อบเจกต์และตัวแปร (Objects & Variables)
 // =============================================================
 
 TM1637Display display(CLK, DIO);  // สร้างอ็อบเจกต์จอภาพ
 HX711 scale1, scale2, scale3;     // สร้างอ็อบเจกต์โหลดเซลล์ 3 ตัว
 
 // ค่าตัวคูณสำหรับแปลงค่าดิบเป็นหน่วยน้ำหนัก (Calibration Factors)
 // ค่านี้ต้องได้จากการทดสอบชั่งน้ำหนักจริง (ต้องทำการ calibrat ใหม่ทุกครั้งหากมีการปรับแต่งรถหรือเปลี่ยนอะไหล่)
 float scale1_factor = -46.2;
 float scale2_factor = -47.7;
 float scale3_factor = -43;
 
 // =============================================================
 // 3. ฟังก์ชันตั้งค่าเริ่มต้น (Setup)
 // =============================================================
 void setup() {
   Serial.begin(115200); // เริ่มต้น Serial Monitor เพื่อดูค่าผ่านคอมพิวเตอร์
 
   // --- ตั้งค่าโหมดของขาดิจิทัล (Pin Mode) ---
   // INPUT_PULLUP: ใช้ตัวต้านทานภายในดึงไฟขึ้น (สถานะปกติ = HIGH, กดปุ่ม = LOW)
   pinMode(SW_FORWARD, INPUT_PULLUP);
   pinMode(SW_BACKWARD, INPUT_PULLUP);
   pinMode(HORN_BTN, INPUT_PULLUP);
 
   // OUTPUT: ขาสำหรับส่งสัญญาณควบคุม
   pinMode(RELAY_ON_OFF, OUTPUT);
   pinMode(RELAY_SUB, OUTPUT);
   pinMode(PLAY_PIN_HORN, OUTPUT);
   pinMode(PLAY_PIN_WEIGHT, OUTPUT);
 
   // --- กำหนดสถานะเริ่มต้น ---
   // รีเลย์ Active LOW ดังนั้นสั่ง HIGH เพื่อปิดการทำงาน
   digitalWrite(RELAY_ON_OFF, HIGH);
   digitalWrite(RELAY_SUB, HIGH);
   
   // ปิดเสียงและไฟแจ้งเตือน
   digitalWrite(PLAY_PIN_HORN, LOW);
   digitalWrite(PLAY_PIN_WEIGHT, LOW);
 
   // --- เริ่มต้นการทำงานของ Load Cell ---
   scale1.begin(25, 26);   // (DT, SCK)
   scale2.begin(32, 33);
   scale3.begin(27, 14);
 
   scale1.set_scale(scale1_factor);
   scale2.set_scale(scale2_factor);
   scale3.set_scale(scale3_factor);
 
   // รีเซ็ตค่าน้ำหนักเป็น 0 (Tare)
   Serial.println("System starting... Taring sensors.");
   scale1.tare(50); 
   scale2.tare(50);
   scale3.tare(50);
 
   // --- ตั้งค่าจอแสดงผล ---
   display.setBrightness(0x0f); // ความสว่างสูงสุด
   display.clear();             // ล้างหน้าจอ
 }
 
 // =============================================================
 // 4. ฟังก์ชันทำงานวนซ้ำ (Loop)
 // =============================================================
 void loop() {
   
   // --- ส่วนที่ 1: อ่านและประมวลผลน้ำหนัก ---
   
   // อ่านค่าเฉลี่ย 20 ครั้งจากแต่ละตัว
   float w1 = scale1.get_units(20);
   float w2 = scale2.get_units(20);
   float w3 = scale3.get_units(20);
 
   // รวมน้ำหนักจากทั้ง 3 จุด (หน่วยกรัม)
   float total_grams = w1 + w2 + w3;
 
   // กรองค่าสัญญาณรบกวนที่ทำให้ค่าติดลบ
   if (total_grams < 0) total_grams = 0;
 
   // แปลงเป็นกิโลกรัม
   float total_kg_float = total_grams / 1000.0;
   int display_kg = 0;
 
   // เงื่อนไขการแสดงผล:
   // - ถ้าน้อยกว่า 1.0 kg ให้แสดง 0
   // - ตั้งแต่ 1.0 kg ขึ้นไป ให้ปัดเศษขึ้นเป็นจำนวนเต็ม (เช่น 1.1 -> 2)
   if (total_kg_float < 1.0) {
     display_kg = 0;
   } else {
     display_kg = (int)ceil(total_kg_float);
   }
 
   // แสดงผลออกทาง Serial Monitor (สำหรับตรวจสอบ)
   Serial.print("Weight: ");
   Serial.print(total_kg_float);
   Serial.println(" kg");
 
   // แสดงผลขึ้นจอ 7-Segment
   display.showNumberDec(display_kg, false);
 
   // --- ส่วนที่ 2: ระบบแจ้งเตือน (Alarm) ---
   
   // ถ้าน้ำหนักเกิน 200 kg ให้ส่งสัญญาณเตือน
   if (display_kg > 200) {
     digitalWrite(PLAY_PIN_WEIGHT, HIGH); // เปิดสัญญาณเตือน
   } else {
     digitalWrite(PLAY_PIN_WEIGHT, LOW);  // ปิดสัญญาณเตือน
   }
 
   // --- ส่วนที่ 3: ระบบแตร (Horn) ---
   
   // ถ้ากดปุ่มแตร (LOW) ให้แตรดัง
   if (digitalRead(HORN_BTN) == LOW) {
     digitalWrite(PLAY_PIN_HORN, HIGH);
   } else {
     digitalWrite(PLAY_PIN_HORN, LOW);
   }
 
   // --- ส่วนที่ 4: ระบบควบคุมมอเตอร์ (Motor Control) ---
   
   // อ่านค่าสวิตช์ทิศทาง
   bool isForwardPressed  = (digitalRead(SW_FORWARD)  == LOW);
   bool isBackwardPressed = (digitalRead(SW_BACKWARD) == LOW);
 
   // ควบคุมรีเลย์ตามเงื่อนไข (เพิ่มความปลอดภัย: ถ้าน้ำหนักเกิน 205kg ห้ามเคลื่อนที่)
   if (isBackwardPressed && display_kg < 205) {
     // กรณีถอยหลัง: รีเลย์ทำงานทั้ง 2 ตัว
     digitalWrite(RELAY_ON_OFF, LOW); // ON
     digitalWrite(RELAY_SUB, LOW);    // ON
   } 
   else if (isForwardPressed && display_kg < 205) {
     // กรณีเดินหน้า: รีเลย์ทำงานเฉพาะตัวหลัก
     digitalWrite(RELAY_ON_OFF, LOW); // ON
     digitalWrite(RELAY_SUB, HIGH);   // OFF
   } 
   else {
     // กรณีไม่กดปุ่ม หรือ น้ำหนักเกิน: หยุดการทำงานทั้งหมด
     digitalWrite(RELAY_ON_OFF, HIGH); // OFF
     digitalWrite(RELAY_SUB, HIGH);    // OFF
   }
 
   // หน่วงเวลาเล็กน้อยเพื่อให้ระบบเสถียร
   delay(50);

 }

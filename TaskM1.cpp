#include <Arduino.h>
#include <SPI.h>       // Needed for RFID communication - MFRC522 talks over SPI
#include <MFRC522.h>   // RFID reader library
#include <Servo.h>     // Controls my valve servo


//  RFID 
// SS and RST are the two pins unique to the RFID module (the rest use hardware SPI: D11/D12/D13)
#define SS_PIN 10
#define RST_PIN 7

MFRC522 rfid(SS_PIN, RST_PIN);   // Create the RFID reader object using those two pins


//  Pins 
// Water sensor and button are both on PORTB (D8-D13) so they can share one Pin Change Interrupt group
#define WATER_PIN 8    // Digital signal from the water sensor
#define BUTTON_PIN 9   // Manual override button

#define BUZZER 6       // Alarm buzzer
#define SERVO_PIN 5    // Servo that acts as my valve

#define GREEN_LED 4    // Heartbeat LED blinks via Timer2, shows the system is alive
#define RED_LED 3      // Alarm LED flashes when water is detected


Servo valve;   // The servo object I use to open/close the valve


// This is the UID of my own registered card scanned once and hardcoded here.
// Anyone scanning a different card will be denied access.
byte authorisedUID[] =
{
  0x4D,
  0x45,
  0xB6,
  0x01
};


// These are only ever touched inside an ISR, so they must be volatile -
// this stops the compiler from optimising away changes it doesn't expect
volatile bool waterFlag = false;      // Set true when the water sensor pin changes
volatile bool buttonFlag = false;     // Set true when the button pin changes
volatile bool heartbeatFlag = false;  // Set true once a second by Timer2

volatile byte lastPortBState;   // Used to figure out which PORTB pin actually changed


// These track the memory of my system across loop iterations
bool alarmActive = false;      // True while the alarm (LED+buzzer) should be flashing
bool valveClosed = false;      // Tracks whether the valve is currently open or closed
bool authorisedUser = false;   // True only after a valid RFID scan - gates the manual button

// Used just to toggle LED/buzzer state each time the alarm loop runs, so they flash rather than stay solid
bool greenState = false;
bool redState = false;
bool buzzerState = false;



//  SETUP 

void setup()
{

  Serial.begin(9600);   // So I can watch everything happening live in Serial Monitor


  SPI.begin();       // Start the SPI bus for RFID communication
  rfid.PCD_Init();   // Initialise the RFID reader itself


  pinMode(WATER_PIN, INPUT);          // Just reading HIGH/LOW from the water sensor

  pinMode(BUTTON_PIN, INPUT_PULLUP);  // Using the internal pull-up so I don't need an external resistor


  pinMode(BUZZER, OUTPUT);

  pinMode(GREEN_LED, OUTPUT);

  pinMode(RED_LED, OUTPUT);


  valve.attach(SERVO_PIN);   // Link the servo object to its physical pin

  openValve();   // Start in a known, safe state valve open, alarm off


  setupPCI();      // Configure the Pin Change Interrupt (water sensor + button)
  setupTimer2();   // Configure the Timer interrupt (heartbeat)


  lastPortBState = PINB;   // Grab the starting pin states before interrupts begin firing


  Serial.println("Water Security System Ready");   // Confirms setup finished successfully

}



// I kept the loop itself totally free of blocking code, everything here is either
// a quick flag check or a fast digitalWrite, so nothing holds up the rest of the system

void loop()
{

  // Only runs the water-handling logic when the ISR actually flagged a change
  if(waterFlag)
  {
    waterFlag = false;   // Clear immediately so I don't process the same event twice
    waterDetected();
  }


  // Same pattern for the button - check the flag, clear it, then act
  if(buttonFlag)
  {
    buttonFlag = false;
    manualButton();
  }


  // Heartbeat flag gets set once a second by Timer2, completely independent of the above
  if(heartbeatFlag)
  {
    heartbeatFlag = false;
    heartbeat();
  }


  // This is the actual alarm behaviour flashing rather than a solid light,
  // achieved just by toggling the state every time loop() runs while alarmActive is true
  if(alarmActive)
  {

    redState = !redState;
    digitalWrite(RED_LED, redState);

    buzzerState = !buzzerState;
    digitalWrite(BUZZER, buzzerState);

  }
  else
  {
    // Make sure both are definitely off once the alarm clears 
    digitalWrite(RED_LED, LOW);
    digitalWrite(BUZZER, LOW);
  }


  checkRFID();   // RFID isn't interrupt-driven 
}



//  WATER 

void waterDetected()
{

  // Only reacts if the sensor is actually reading wet
  if(digitalRead(WATER_PIN))
  {

    Serial.println("WATER DETECTED");

    alarmActive = true;   // Kicks off the flashing alarm in the main loop
    closeValve();         // Immediately protect whatever's downstream of the valve

  }

}



//  BUTTON 

void manualButton()
{

  // This is my access-control decision:
  if(!authorisedUser)
  {
    Serial.println("RFID required before manual control");
    return;   //  early Button press is ignored entirely
  }


  Serial.println("Manual button pressed");


  // if it's closed, open it (and clear any alarm) if it's open, close it
  if(valveClosed)
  {
    valve.write(0);
    valveClosed = false;
    alarmActive = false;   // Authorised user opening the valve also silences the alarm

    digitalWrite(RED_LED, LOW);
    digitalWrite(BUZZER, LOW);

    Serial.println("Valve OPEN");

  }
  else
  {
    valve.write(90);
    valveClosed = true;

    Serial.println("Valve CLOSED");
  }

}



// SERVO 

void closeValve()
{
  valve.write(90);       // closed
  valveClosed = true;
  Serial.println("Valve CLOSED");
}


void openValve()
{
  valve.write(0);         // open position
  valveClosed = false;
  alarmActive = false;    // Also used at startup to guarantee a clean initial state
  Serial.println("Valve OPEN");
}




void checkRFID()
{

  // Both of these return false if there's no card being read right now-
  if(!rfid.PICC_IsNewCardPresent())
    return;

  if(!rfid.PICC_ReadCardSerial())
    return;


  bool valid = true;

  Serial.print("UID: ");

  // Compare every byte of the scanned card against my hardcoded authorised UID
  for(byte i=0; i<rfid.uid.size; i++)
  {
    Serial.print(rfid.uid.uidByte[i], HEX);
    Serial.print(" ");

    if(rfid.uid.uidByte[i] != authorisedUID[i])
    {
      valid = false;   // Even one mismatched byte fails the whole check
    }
  }

  Serial.println();


  if(valid)
  {
    authorisedUser = true;   // Unlocks the manual button for this session
    Serial.println("AUTHORISED");
    openValve();              // Also immediately clears any active alarm
  }
  else
  {
    Serial.println("DENIED");   // authorisedUser stays false - nothing changes
  }


  rfid.PICC_HaltA();   // Stop communication with this card so it can be read again later

}



// Sets up the Pin Change Interrupt for PORTB - this is what lets D8 and D9
// both trigger the same interrupt vector

void setupPCI()
{
  PCICR |= (1 << PCIE0);     // Turn on pin change interrupts for the whole PORTB group

  PCMSK0 |= (1 << PCINT0);   // Specifically watch D8 (water sensor)
  PCMSK0 |= (1 << PCINT1);   // Specifically watch D9 (button)
}


// This single ISR handles BOTH D8 and D9 
ISR(PCINT0_vect)
{
  byte current = PINB;
  byte changed = current ^ lastPortBState;

  if(changed & (1<<PB0))   // Bit 0 = D8 = water sensor
  {
    waterFlag = true;
  }

  if(changed & (1<<PB1))   // Bit 1 = D9 = button
  {
    buttonFlag = true;
  }

  lastPortBState = current;   // Save for next time so I can detect the next change correctly
}



// Configures Timer2 to interrupt on its own schedule, completely separate
// from anything sensor-related - this is what proves my PCI and Timer logic
// run concurrently rather than one blocking the other

void setupTimer2()
{
  noInterrupts();   // Pause interrupts briefly while I set the registers, to avoid a glitch mid-configuration

  TCCR2A = 0;
  TCCR2B = 0;
  TCNT2 = 0;

  OCR2A = 249;            // Compare value together with the prescaler, this sets my interrupt frequency

  TCCR2A |= (1<<WGM21);   // CTC mode - resets the counter automatically once it hits OCR2A

  TCCR2B |= (1<<CS22);    // Prescaler of 64 slows the timer down to a usable rate

  TIMSK2 |= (1<<OCIE2A);  // Actually enable the compare-match interrupt

  interrupts();   // Resume interrupts now that setup is done
}


// Fires very frequently 

ISR(TIMER2_COMPA_vect)
{
  static int counter = 0;

  counter++;

  if(counter >= 250)   // 250 interrupts gets me close to a 1 second interval
  {
    heartbeatFlag = true;
    counter = 0;
  }
}



// Simple toggle - called from loop() whenever heartbeatFlag is set

void heartbeat()
{
  greenState = !greenState;
  digitalWrite(GREEN_LED, greenState);

  Serial.println("Heartbeat");   // Lets me visually confirm in Serial Monitor that Timer2 never stops,
 // even while the alarm is actively running
}
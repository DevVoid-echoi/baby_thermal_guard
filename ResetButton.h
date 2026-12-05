
#ifdef BOARD_BUTTON_PIN

volatile bool     g_buttonPressed = false;
volatile uint32_t g_buttonPressTime = -1;

void button_action(void)
{
  BlynkState::set(MODE_RESET_CONFIG);
}

void button_poll() {
#if BOARD_BUTTON_ACTIVE_LOW
  bool s = !digitalRead(BOARD_BUTTON_PIN);
#else
  bool s = digitalRead(BOARD_BUTTON_PIN);
#endif
  if (s && !g_buttonPressed) { g_buttonPressTime = millis(); g_buttonPressed = true;
    DEBUG_PRINT("Hold the button for 10 seconds to reset configuration..."); }
  else if (!s && g_buttonPressed) { g_buttonPressed = false;
    if (millis() - g_buttonPressTime >= BUTTON_HOLD_TIME_ACTION) button_action();
    g_buttonPressTime = -1; }
}
void button_init() {
  pinMode(BOARD_BUTTON_PIN, BOARD_BUTTON_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);
  edgentTimer.setInterval(20L, button_poll);
}

#else

#define g_buttonPressed     false
#define g_buttonPressTime   0

void button_init() {}

#endif

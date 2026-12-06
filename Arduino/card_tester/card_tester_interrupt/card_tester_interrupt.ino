#if defined(CONTROLLINO_MINI)
#include "pins_controllino.h"
#else
#include "pins_arduino.h"
#endif
#include "tester_constants.h"

volatile char state = STATE_UNKNOWN;
volatile bool releasing_end_switch = false;
volatile char end_switch_position = STATE_UNKNOWN;

void stop_running()
{
  const bool door_open = digitalRead(PIN_CLOSED) == HIGH;
  const bool switch_pressed = digitalRead(PIN_SWITCH) == LOW;

  if (!door_open && !switch_pressed)
  {
    releasing_end_switch = false;
    end_switch_position = STATE_UNKNOWN;
    if (state == STATE_DOOR_OPEN)
      state = STATE_STOPPED;
    return;
  }

  if (!door_open && releasing_end_switch)
    return;

  digitalWrite(PIN_FORWARD, LOW);
  digitalWrite(PIN_BACKWARD, LOW);

  if (door_open)
  {
    releasing_end_switch = false;
    state = STATE_DOOR_OPEN;
  }
  else if (state == STATE_MOVING_FORWARD)
  {
    releasing_end_switch = false;
    end_switch_position = STATE_UP;
    state = STATE_UP;
  }
  else if (state == STATE_MOVING_BACKWARD)
  {
    releasing_end_switch = false;
    end_switch_position = STATE_DOWN;
    state = STATE_DOWN;
  }
  else if (state == STATE_DOOR_OPEN)
  {
    state = end_switch_position == STATE_UNKNOWN ? STATE_STOPPED : end_switch_position;
  }
}

void send_state(char current_state)
{
  Serial.println(current_state);
}

void move_forward()
{
  if (digitalRead(PIN_CLOSED) == HIGH)
  {
    stop_running();
    return;
  }

  const bool switch_pressed = digitalRead(PIN_SWITCH) == LOW;
  if (switch_pressed && state != STATE_DOWN)
    return;

  releasing_end_switch = switch_pressed;
  digitalWrite(PIN_BACKWARD, LOW);
  digitalWrite(PIN_FORWARD, HIGH);
  state = STATE_MOVING_FORWARD;
}

void move_backward()
{
  if (digitalRead(PIN_CLOSED) == HIGH)
  {
    stop_running();
    return;
  }

  const bool switch_pressed = digitalRead(PIN_SWITCH) == LOW;
  if (switch_pressed && state != STATE_UP)
    return;

  releasing_end_switch = switch_pressed;
  digitalWrite(PIN_FORWARD, LOW);
  digitalWrite(PIN_BACKWARD, HIGH);
  state = STATE_MOVING_BACKWARD;
}

bool is_valid_command(char data)
{
  switch (data)
  {
    case COMMAND_FORWARD:
    case COMMAND_BACKWARD:
    case COMMAND_STOP:
    case COMMAND_RESET:
    case COMMAND_RESET_UP:
    case COMMAND_GET_STATE:
      return true;
    default:
      return false;
  }
}

void perform_command(char command)
{
  switch (command)
  {
    case COMMAND_STOP:
      digitalWrite(PIN_FORWARD, LOW);
      digitalWrite(PIN_BACKWARD, LOW);
      releasing_end_switch = false;
      if (digitalRead(PIN_CLOSED) == HIGH)
        state = STATE_DOOR_OPEN;
      else if (digitalRead(PIN_SWITCH) == LOW && end_switch_position != STATE_UNKNOWN)
        state = end_switch_position;
      else
        state = STATE_STOPPED;
      break;
    case COMMAND_FORWARD:
    case COMMAND_RESET_UP:
      move_forward();
      break;
    case COMMAND_BACKWARD:
    case COMMAND_RESET:
      move_backward();
      break;
  }
}

void setup()
{
  Serial.begin(9600);

  pinMode(PIN_CLOSED, INPUT_PULLUP);
  pinMode(PIN_SWITCH, INPUT_PULLUP);
  pinMode(PIN_FORWARD, OUTPUT);
  pinMode(PIN_BACKWARD, OUTPUT);

  digitalWrite(PIN_FORWARD, LOW);
  digitalWrite(PIN_BACKWARD, LOW);

  state = STATE_STOPPED;
  attachInterrupt(digitalPinToInterrupt(PIN_CLOSED), stop_running, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_SWITCH), stop_running, CHANGE);
  stop_running();
}

void loop()
{
  bool report_requested = false;

  if (Serial.available() > 0)
  {
    const char data = Serial.read();
    if (is_valid_command(data))
    {
      report_requested = data == COMMAND_GET_STATE;
      if (!report_requested)
        perform_command(data);
    }
  }

  stop_running();

  const char current_state = state;
  static char previous_state = STATE_UNKNOWN;
  if (report_requested || current_state != previous_state)
    send_state(current_state);

  previous_state = current_state;
}

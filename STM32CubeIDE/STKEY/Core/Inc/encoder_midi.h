/**
 ******************************************************************************
 * @file    encoder_midi.h
 * @brief   STKEY: encoders -> MIDI Control Change, RGB LEDs below the encoders
 ******************************************************************************
 */

#ifndef ENCODER_MIDI_H_
#define ENCODER_MIDI_H_

#ifdef __cplusplus
extern "C"
{
#endif

    /* Call from the main loop after Keyscan_Task() and USB_Task(), before RgbLed_Task(). */
    void EncoderMidi_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* ENCODER_MIDI_H_ */

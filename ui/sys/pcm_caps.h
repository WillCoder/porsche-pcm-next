/*
 * pcm_caps.h — PCM Next UI Capability Contract
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 * Declares compile-time feature and presentation capabilities exposed by
 * the host runtime to the UI layer. Features set to 0 are omitted from UI
 * rendering rather than drawn with placeholder or fabricated data.
 */
#ifndef PCM_CAPS_H
#define PCM_CAPS_H

/* Media & Bluetooth transport */
#define CAP_PLAY_PAUSE        1
#define CAP_NEXT_PREV         1
#define CAP_SHUFFLE_REPEAT    1
#define CAP_SEEK              0  /* Streaming transport has no random-seek timeline */
#define CAP_ALBUM_ART         0  /* Metadata profile does not provide cover images */
#define CAP_LYRICS            0
#define CAP_FAVORITE_SYNC     0
#define CAP_AUDIO_SPECTRUM    0  /* Host UI layer receives no raw PCM samples */
#define CAP_BROWSE_LIBRARY    0
#define CAP_TRACK_TEXT        1
#define CAP_TRACK_INDEX       0  /* Track index omitted when phone reports inconsistent totals */
#define CAP_PHONE_BATTERY     0
#define CAP_AUX_DETECT        0
#define CAP_RDS_NAME          0
#define CAP_REMOTE_RESUME     1

/* Display & graphics */
#define CAP_FULLSCREEN_OVERLAY 1
#define CAP_PARTIAL_REDRAW     1
#define CAP_SCREEN_TRANSITION  0  /* Disabled on low-bandwidth targets via plat_can_animate() */
#define CAP_ROTATE_BLIT        0
#define CAP_GAUSSIAN_BLUR      0

/* Input & telephony */
#define CAP_READ_INPUT         1
#define CAP_PHONE_HANGUP       1
#define CAP_CALL_STATE         1
#define CAP_PHONE_DIAL         1
#define CAP_PIM_CONTACTS       1
#define CAP_CALL_HISTORY       1
#define CAP_PHONE_LINK         0
#define CAP_CALL_DURATION      0
#define CAP_NUMBER_TYPE_LABEL  0
#define CAP_CONTACT_PHOTO      0

/* Compile-time structural guards against fabricated UI elements */
#if CAP_AUDIO_SPECTRUM
#error "CAP_AUDIO_SPECTRUM requires verified PCM audio sample input"
#endif
#if CAP_ALBUM_ART
#error "CAP_ALBUM_ART requires verified cover-art transport support"
#endif
#if CAP_CALL_DURATION || CAP_NUMBER_TYPE_LABEL || CAP_CONTACT_PHOTO
#error "Unsupported phone fields must remain disabled until data sources exist"
#endif

#define PCM_CAT_(a, b) a##b
#define PCM_CAT(a, b)  PCM_CAT_(a, b)
#define PCM_REQUIRE_CAP(c) \
    typedef char PCM_CAT(pcm_cap_required_at_line_, __LINE__)[(c) ? 1 : -1]

#endif /* PCM_CAPS_H */

#include "DefaultModes.h"

#include "../Colors/ColorTypes.h"

// Here is the array of 'default modes' that are assigned to
// the device upon factory reset.
//
// NOTE: these are all multi led patterns so a paired group of axons each show
//       their own slice of the whole pattern
const default_mode_entry default_modes[] = {
  // first so a newly paired group shows it right away
  {
    PATTERN_WARPWORM, 2, {
      RGB_GREEN,
      0x26004B,
    }
  },
  {
    PATTERN_HUE_SCROLL, 2, {
      RGB_RED,
      RGB_BLUE,
    }
  },
  {
    PATTERN_THEATER_CHASE, 3, {
      RGB_CYAN,
      0x5500AB,
      RGB_OFF,
    }
  },
  {
    PATTERN_CHASER, 2, {
      RGB_ORANGE,
      0x00AB55,
    }
  },
  {
    PATTERN_ZIGZAG, 6, {
      RGB_OFF,
      0x56D400,
      0x5500AB,
      RGB_OFF,
      RGB_RED,
      0x700000,
    }
  },
  {
    PATTERN_ZIPFADE, 3, {
      RGB_PINK,
      RGB_CYAN,
      RGB_YELLOW,
    }
  },
  {
    PATTERN_DRIP, 3, {
      RGB_BLUE,
      RGB_WHITE,
      RGB_CYAN,
    }
  },
  {
    PATTERN_DRIPMORPH, 3, {
      RGB_RED,
      RGB_GREEN,
      RGB_BLUE,
    }
  },
  {
    PATTERN_DOUBLESTROBE, 3, {
      RGB_MAGENTA,
      RGB_GREEN,
      RGB_ORANGE,
    }
  },
  {
    PATTERN_METEOR, 3, {
      RGB_WHITE,
      RGB_PURPLE,
      RGB_CYAN,
    }
  },
  {
    PATTERN_SPARKLETRACE, 3, {
      0x26004B,
      RGB_YELLOW,
      RGB_CYAN,
    }
  },
  {
    PATTERN_VORTEXWIPE, 3, {
      0x00AB55,
      0x7F0081,
      0xAA381C,
    }
  },
  {
    PATTERN_WARP, 3, {
      RGB_BLUE,
      RGB_PINK,
      0x00AB55,
    }
  },
  {
    PATTERN_SNOWBALL, 3, {
      RGB_WHITE,
      RGB_BLUE,
      0x5500AB,
    }
  },
  {
    PATTERN_FILL, 7, {
      RGB_RED,
      RGB_ORANGE,
      RGB_YELLOW,
      RGB_GREEN,
      RGB_CYAN,
      RGB_BLUE,
      RGB_PURPLE,
    }
  },
  {
    PATTERN_BOUNCE, 2, {
      RGB_MAGENTA,
      RGB_CYAN,
    }
  }
};

// exposed size of the default modes array
const uint8_t num_default_modes = (sizeof(default_modes) / sizeof(default_modes[0]));

// compile time assert for max modes count check
static_assert(MAX_MODES == (sizeof(default_modes) / sizeof(default_modes[0])),
  "Incorrect number of default modes! Ensure default_modes array has "
  EXPAND_AND_QUOTE(MAX_MODES) " enties");

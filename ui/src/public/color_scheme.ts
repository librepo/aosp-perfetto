import {Color} from './color';

// |ColorScheme| defines a collection of colors which can be used for various UI
// elements. In the future we would expand this interface to include light and
// dark variants.

export interface ColorScheme {
  // The base color to be used for the bulk of the element.
  readonly base: Color;

  // A variant on the base color, commonly used for highlighting.
  readonly variant: Color;

  // Grayed out color to represent a disabled state.
  readonly disabled: Color;

  // Appropriate colors for text to be displayed on top of the above colors.
  readonly textBase: Color;
  readonly textVariant: Color;
  readonly textDisabled: Color;
}

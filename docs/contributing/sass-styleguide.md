# Sass styleguide

There is more than one way to write CSS; and this document aspires to set some
guidelines on how to write CSS for Perfetto UI; with a main goal of ensuring
visual consistency.

We use Sass as a CSS preprocessor, and semantic class names for UI components.
Semantic class names have some disadvantages, documented
[elsewhere](https://adamwathan.me/css-utility-classes-and-separation-of-concerns/);
but those have been used in the Perfetto UI historically and changing the code
to use utility classes instead would be a rather large rewrite of the existing
code.

In order to achieve some benefits of utility classes, e.g. to share the CSS
definitions across several components to ensure cohesiveness of look and feel,
the recommendation is to use Sass mixins.

For example, when defining a font attributes (such as `font-face`,
`font-weight`, `color` and so on) instead of writing them inline in a class
definition directly; try to reuse one of the font mixins defined in
`fonts.scss`. If there is no appropriate mixin definition, add a new one.
Preferrably, a name of a new mixin should be as generic as possible.

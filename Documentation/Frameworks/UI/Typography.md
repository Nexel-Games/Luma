# Typography

Runtime typography is split into layout, font resources, and draw generation. None depends on
Slate.

## Text data

`TextComponent` stores UTF-8 content, font asset reference, pixel size, color, line spacing,
horizontal and vertical alignment, and no-wrap, character-wrap, or word-wrap behavior. It is part
of every element definition/runtime element and round-trips through `.lcanvas`.

## Font resources

`FontProvider` is the resource boundary consumed by `TextLayouter`. `RuntimeFontProvider` is the
production implementation supplied in `Luma::UIRuntime`:

- resolves a Canvas font reference through an optional path resolver;
- reads TTF/OTF font data on demand;
- bakes a size-specific coverage atlas with the vendored `stb_truetype`;
- uploads RGBA8 atlas data through `Renderer::CreateTexture`;
- reuses one atlas per font/rounded pixel size;
- destroys every owned GPU texture during provider teardown.

The current baked range is printable Basic Latin. Unsupported codepoints return an explicit miss;
the layouter tries U+FFFD and then `?`, records `missingGlyphs`, and never silently indexes invalid
atlas data. Broader Unicode shaping and dynamic glyph pages remain required before claiming complex
script support.

## Layout and caching

`TextLayouter` decodes UTF-8, applies explicit newlines, word or character wrapping, line spacing,
and horizontal/vertical alignment inside the element rectangle. Results are cached by provider,
font, size, content, bounds, wrapping, spacing, and alignment. Unchanged text reuses the prior glyph
positions without reshaping every frame.

## Rendering

Each positioned glyph emits a textured quad using its atlas texture and UVs. Text is clipped to its
element rectangle, inherits hierarchy opacity, and batches consecutive glyphs sharing atlas and
clip state.

Verified coverage includes UTF-8 decoding, fallback, word/character wrapping, alignment, cache
reuse, real Open Sans baking, renderer texture ownership, native glyph geometry, Vulkan atlas
upload, and validation-clean teardown.

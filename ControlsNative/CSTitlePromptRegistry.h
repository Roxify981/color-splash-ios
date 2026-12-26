#ifndef CS_TITLE_PROMPT_REGISTRY_H
#define CS_TITLE_PROMPT_REGISTRY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Read-only from guest hooks, populated by the native iOS input owner.
   Stable action IDs match PadAction. Source 0=touch,1=keyboard,2=controller.
   Commit is atomic across every row; omitted rows are unbound.
   No guest allocation, guessed address, title layout or GPU drawing here. */
enum {CS_TITLE_PROMPT_COUNT=29};
enum {CS_PROMPT_OK=0,CS_PROMPT_BUFFER_SMALL=1,CS_PROMPT_STALE=2,CS_PROMPT_INVALID=3};
typedef struct {
    uint64_t revision;
    uint32_t source;
    uint32_t bound;
    size_t text_units,title_units,symbol_bytes;
} CSTitlePromptInfo;
/* Main-thread single publisher. Tokens are distinct; failed/new transactions
   cannot overwrite a committed snapshot until a valid commit. */
// Main-thread boot-time device idiom: 1=iPad, 2=iPhone; unknown leaves stock wording.
void cs_title_screen_device(unsigned device);
uint64_t cs_title_prompts_begin(uint32_t source);
bool cs_title_prompts_put(uint64_t transaction,uint32_t action,
    const char *text,size_t textBytes,const char *titleSafe,size_t titleBytes,
    const char *symbol,size_t symbolBytes);
bool cs_title_prompts_commit(uint64_t transaction);
void cs_title_prompts_abort(uint64_t transaction);
void cs_title_prompts_clear(void);
/* Copy host UTF-16 code units (native endian) for an authentic guest text hook
   to marshal to its actual encoding. No implicit NUL. expectedRevision=0
   reads current, nonzero enforces snapshot consistency. To learn required
   capacities call with null/zero buffers, then retry with returned revision.
   No partial fields on BUFFER_SMALL or STALE. A hardware glyph name is a host
   SF Symbol identifier only; title uses titleSafe/exact text and its own font. */
uint32_t cs_title_prompts_copy(uint32_t action,uint64_t expectedRevision,
    CSTitlePromptInfo *info,uint16_t *text,size_t textCapacity,
    uint16_t *titleSafe,size_t titleCapacity,char *symbol,size_t symbolCapacity);
/* Transform only verified stock controller PUA codes in already-resolved
   UTF-16 title text. Keep unknown glyphs/touch icon untouched. Raw MSBT
   control-tag streams are NOT eligible. No truncation or partial output.
   Generic title font defaults to safe ASCII shape names; use supportedShapes
   only after the actual title page font has verified native glyph coverage.
   Both transformations reject input or output longer than 4096 UTF-16 units. */
enum {CS_GLYPH_UNCHANGED=0,CS_GLYPH_CHANGED=1,CS_GLYPH_BUFFER_SMALL=2,CS_GLYPH_INVALID=3};
uint32_t cs_title_replace_controller_glyphs(const uint16_t *source,size_t units,
    uint16_t *out,size_t capacity,size_t *written,bool supportedShapes);
uint64_t cs_title_prompt_replacements(void);
// Explicit native font coverage mask. Call only after verifying the actual
// font set; omitted symbols use stable readable ASCII names.
enum {CS_GLYPH_SHAPE_CROSS=1,CS_GLYPH_SHAPE_CIRCLE=2,CS_GLYPH_SHAPE_SQUARE=4,CS_GLYPH_SHAPE_TRIANGLE=8,CS_GLYPH_SHAPES_ALL=15};
uint32_t cs_title_replace_controller_glyphs_with_shapes(const uint16_t *source,size_t units,
    uint16_t *out,size_t capacity,size_t *written,uint32_t supportedShapeMask);
/* Raw MSBT UTF-16 message data (terminator excluded). Preserve tags 0x000E
   (group/type/byte length/payload) and 0x000F (group/type) byte-exactly.
   Nintendo face marks use verified stock icons, Xbox and keyboard use keycaps.
   Unknown, touch & unbound glyphs unchanged; reject truncation/odd tag widths.
   Revision identifies the atomic mapping used for immutable message caching. */
uint32_t cs_title_replace_msbt_controller_glyphs(const uint16_t *source,size_t units,
    uint16_t *out,size_t capacity,size_t *written,uint64_t *revision,bool supportedShapes);
uint32_t cs_title_replace_msbt_controller_glyphs_with_shapes(const uint16_t *source,size_t units,
    uint16_t *out,size_t capacity,size_t *written,uint64_t *revision,uint32_t supportedShapeMask);
#ifdef __cplusplus
}
#endif
#endif

/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/

#include "sinxos/gui/core/font/ft2/ltd-ft2.h"

#ifdef CONFIG_USE_FREETYPE

#include "sinxos/gui/core/font/ft2/ltd-ft2-private.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/assert.h"


#define ft_ctx LTD_GLOBAL_DEFAULT()->ft_context
#define LTD_FREETYPE_OUTLINE_REF_SIZE_DEF 128

#if CONFIG_FREETYPE_CACHE_FT_GLYPH_CNT <= 0
    #error "CONFIG_FREETYPE_CACHE_FT_GLYPH_CNT must be greater than 0"
#endif


/* Use the pointer storing pathname as the unique request ID of the face */
typedef struct {
    char * pathname;
    int ref_cnt;
} face_id_node_t;


static FT_Error ltd_freetype_face_requester(FTC_FaceID face_id, FT_Library library, FT_Pointer req_data, FT_Face * aface);
static void ltd_freetype_cleanup(ltd_freetype_context_t * ctx);
static FTC_FaceID ltd_freetype_req_face_id(ltd_freetype_context_t * ctx, const char * pathname);
static void ltd_freetype_drop_face_id(ltd_freetype_context_t * ctx, FTC_FaceID face_id);
static bool freetype_on_font_create(ltd_freetype_font_dsc_t * dsc);
static void freetype_on_font_set_cbs(ltd_freetype_font_dsc_t * dsc);

static bool cache_node_cache_create_cb(ltd_freetype_cache_node_t * node, void * user_data);
static void cache_node_cache_free_cb(ltd_freetype_cache_node_t * node, void * user_data);
static ltd_cache_compare_res_t cache_node_cache_compare_cb(const ltd_freetype_cache_node_t * lhs, const ltd_freetype_cache_node_t * rhs);

bool ltd_freetype_init(uint32_t max_faces, uint32_t max_sizes, uint32_t max_kilobytes)
{
    if(ft_ctx) {
        LTD_LOG_WARN("freetype already initialized");
        return false;
    }

    ft_ctx = calloc(1, sizeof(ltd_freetype_context_t));
    assert(ft_ctx);
    if(!ft_ctx) {
        LTD_LOG_ERROR("malloc failed for ltd_freetype_context_t");
        return false;
    }

    ltd_freetype_context_t * ctx = ltd_freetype_get_context();
    FT_Error error;

    error = FT_Init_FreeType(&ctx->library);
    if(error) {
        FT_ERROR_MSG("FT_Init_FreeType", error);
        return false;
    }

    error = FTC_Manager_New(ctx->library,
                            max_faces,
                            max_sizes,
                            max_kilobytes * 1024,
                            ltd_freetype_face_requester,
                            NULL,
                            &ctx->cache_manager);
    if(error) {
        FT_ERROR_MSG("FTC_Manager_New", error);
        ltd_freetype_cleanup(ctx);
        return false;
    }

    error = FTC_CMapCache_New(ctx->cache_manager, &ctx->cmap_cache);
    if(error) {
        FT_ERROR_MSG("FTC_CMapCache_New", error);
        ltd_freetype_cleanup(ctx);
        return false;
    }

    ltd_ll_init(&ctx->face_id_ll, sizeof(face_id_node_t));

    ltd_cache_ops_t ops = {
        .compare_cb = (ltd_cache_compare_cb_t)cache_node_cache_compare_cb,
        .create_cb = (ltd_cache_create_cb_t)cache_node_cache_create_cb,
        .free_cb = (ltd_cache_free_cb_t)cache_node_cache_free_cb,
    };
    ctx->cache_node_cache = ltd_cache_create(&ltd_cache_class_lru_rb_count, sizeof(ltd_freetype_cache_node_t), INT32_MAX, ops);

    return true;
}

void ltd_freetype_uninit(void)
{
    ltd_freetype_context_t * ctx = ltd_freetype_get_context();
    ltd_freetype_cleanup(ctx);

    free(ft_ctx);
    ft_ctx = NULL;
}

ltd_font_t * ltd_freetype_font_create(const char * pathname, ltd_freetype_font_render_mode_t render_mode, uint32_t size,
                                    ltd_freetype_font_style_t style)
{
    assert(pathname);
    assert(size > 0);

    size_t pathname_len = strlen(pathname);
    assert(pathname_len > 0);

    ltd_freetype_context_t * ctx = ltd_freetype_get_context();

    ltd_freetype_cache_node_t search_key = {
        .pathname = ltd_freetype_req_face_id(ctx, pathname),
        .style = style,
        .render_mode = render_mode,
    };

    bool cache_hitting = true;
    ltd_cache_entry_t * cache_node_entry = ltd_cache_acquire(ctx->cache_node_cache, &search_key, NULL);
    if(cache_node_entry == NULL) {
        cache_hitting = false;
        cache_node_entry = ltd_cache_acquire_or_create(ctx->cache_node_cache, &search_key, NULL);
        if(cache_node_entry == NULL) {
            ltd_freetype_drop_face_id(ctx, (FTC_FaceID)search_key.pathname);
            LTD_LOG_ERROR("cache node creating failed");
            return NULL;
        }
    }

    ltd_freetype_font_dsc_t * dsc = calloc(1, sizeof(ltd_freetype_font_dsc_t));
    assert(dsc);

    dsc->face_id = (FTC_FaceID)search_key.pathname;
    dsc->render_mode = render_mode;
    dsc->context = ctx;
    dsc->size = size;
    dsc->style = style;
    dsc->magic_num = LTD_FREETYPE_FONT_DSC_MAGIC_NUM;
    dsc->cache_node = ltd_cache_entry_get_data(cache_node_entry);
    dsc->cache_node_entry = cache_node_entry;

    if(cache_hitting == false && freetype_on_font_create(dsc) == false) {
        ltd_cache_release(ctx->cache_node_cache, dsc->cache_node_entry, NULL);
        ltd_freetype_drop_face_id(ctx, dsc->face_id);
        free(dsc);
        return NULL;
    }
    freetype_on_font_set_cbs(dsc);

    FT_Face face = dsc->cache_node->face;
    FT_Set_Pixel_Sizes(face, 0, size);

    ltd_font_t * font = &dsc->font;
    font->dsc = dsc;
    font->subpx = LTD_FONT_SUBPX_NONE;
    font->line_height = FT_F26DOT6_TO_INT(face->size->metrics.height);
    font->base_line = -FT_F26DOT6_TO_INT(face->size->metrics.descender);

    FT_Fixed scale = face->size->metrics.y_scale;
    int8_t thickness = FT_F26DOT6_TO_INT(FT_MulFix(scale, face->underline_thickness));
    font->underline_position = FT_F26DOT6_TO_INT(FT_MulFix(scale, face->underline_position));
    font->underline_thickness = thickness < 1 ? 1 : thickness;

    return font;
}

void ltd_freetype_set_font_size(ltd_font_t* font, int fontsize)
{
    ltd_freetype_font_dsc_t* dsc = (ltd_freetype_font_dsc_t*)font->dsc;
    FT_Set_Pixel_Sizes(dsc->cache_node->face, 0, fontsize);
}


void ltd_freetype_font_delete(ltd_font_t * font)
{
    assert(font);
    ltd_freetype_context_t * ctx = ltd_freetype_get_context();
    ltd_freetype_font_dsc_t * dsc = (ltd_freetype_font_dsc_t *)(font->dsc);
    assert(dsc);
    LTD_ASSERT_FREETYPE_FONT_DSC(dsc);

    ltd_cache_release(ctx->cache_node_cache, dsc->cache_node_entry, NULL);
    if(ltd_cache_entry_get_ref(dsc->cache_node_entry) == 0) {
        ltd_cache_drop(ctx->cache_node_cache, dsc->cache_node, NULL);
    }

    ltd_freetype_drop_face_id(dsc->context, dsc->face_id);

    /* invalidate magic number */
    memset(dsc, 0, sizeof(ltd_freetype_font_dsc_t));
    free(dsc);
}

ltd_freetype_context_t * ltd_freetype_get_context(void)
{
    return LTD_GLOBAL_DEFAULT()->ft_context;
}

FT_Size ltd_freetype_lookup_size(const ltd_freetype_font_dsc_t * dsc)
{
    FT_Error error;
    ltd_freetype_context_t * ctx = dsc->context;

    FT_Size ft_size;
    struct FTC_ScalerRec_ scaler;
    scaler.face_id = dsc->face_id;
    scaler.width = dsc->size;
    scaler.height = dsc->size;
    scaler.pixel = 1;
    error = FTC_Manager_LookupSize(ctx->cache_manager, &scaler, &ft_size);

    if(error) {
        FT_ERROR_MSG("FTC_Manager_LookupSize", error);
        return NULL;
    }

    return ft_size;
}

void ltd_freetype_italic_transform(FT_Face face)
{
    assert(face);
    FT_Matrix matrix;
    matrix.xx = FT_INT_TO_F16DOT16(1);
    matrix.xy = 0x5800;
    matrix.yx = 0;
    matrix.yy = FT_INT_TO_F16DOT16(1);
    FT_Set_Transform(face, &matrix, NULL);
}

const char * ltd_freetype_get_pathname(FTC_FaceID face_id)
{
    assert(face_id);
    return (const char *)face_id;
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

static bool freetype_on_font_create(ltd_freetype_font_dsc_t * dsc)
{
    ltd_cache_t * glyph_cache = ltd_freetype_create_glyph_cache();
    if(glyph_cache == NULL) {
        LTD_LOG_ERROR("glyph cache creating failed");
        return false;
    }
    dsc->cache_node->glyph_cache = glyph_cache;

    ltd_cache_t * draw_data_cache = NULL;
    if(dsc->render_mode == LTD_FREETYPE_FONT_RENDER_MODE_BITMAP) {
        draw_data_cache = ltd_freetype_create_draw_data_image();
    }
    else if(dsc->render_mode == LTD_FREETYPE_FONT_RENDER_MODE_OUTLINE) {
        draw_data_cache = ltd_freetype_create_draw_data_outline();
    }
    else {
        LTD_LOG_ERROR("unknown render mode");
        return false;
    }

    if(draw_data_cache == NULL) {
        LTD_LOG_ERROR("draw data cache creating failed");
        return false;
    }

    dsc->cache_node->draw_data_cache = draw_data_cache;

    return true;
}

static void freetype_on_font_set_cbs(ltd_freetype_font_dsc_t * dsc)
{
    ltd_freetype_set_cbs_glyph(dsc);
    if(dsc->render_mode == LTD_FREETYPE_FONT_RENDER_MODE_BITMAP) {
        ltd_freetype_set_cbs_image_font(dsc);
    }
    else if(dsc->render_mode == LTD_FREETYPE_FONT_RENDER_MODE_OUTLINE) {
        ltd_freetype_set_cbs_outline_font(dsc);
    }
}

static FT_Error ltd_freetype_face_requester(FTC_FaceID face_id,
                                           FT_Library library,
                                           FT_Pointer req_data,
                                           FT_Face * aface)
{
    const char * pathname = ltd_freetype_get_pathname(face_id);

    FT_Error error = FT_New_Face(library, pathname, 0, aface);
    if(error) {
        FT_ERROR_MSG("FT_New_Face", error);
        LTD_LOG_ERROR("error pathname = %s", pathname);
    }
    return error;
}

static void ltd_freetype_cleanup(ltd_freetype_context_t * ctx)
{
    assert(ctx);
    if(ctx->cache_node_cache) {
        ltd_cache_destroy(ctx->cache_node_cache, NULL);
        ctx->cache_node_cache = NULL;
    }

    if(ctx->cache_manager) {
        FTC_Manager_Done(ctx->cache_manager);
        ctx->cache_manager = NULL;
    }

    if(ctx->library) {
        FT_Done_FreeType(ctx->library);
        ctx->library = NULL;
    }
}

static FTC_FaceID ltd_freetype_req_face_id(ltd_freetype_context_t * ctx, const char * pathname)
{
    size_t len = strlen(pathname);
    assert(len > 0);

    ltd_ll_t * ll_p = &ctx->face_id_ll;
    face_id_node_t * node;

    /* search cache */
    LTD_LL_READ(ll_p, node) {
        if(strcmp(node->pathname, pathname) == 0) {
            node->ref_cnt++;
            LTD_LOG_INFO("reuse face_id: %s, ref_cnt = %d", node->pathname, node->ref_cnt);
            return node->pathname;
        }
    }

    /* insert new cache */
    node = ltd_ll_ins_tail(ll_p);
    assert(node);

    node->pathname = malloc(len + 1);
    assert(node->pathname);
    strcpy(node->pathname, pathname);

    LTD_LOG_INFO("add face_id: %s", node->pathname);

    node->ref_cnt = 1;
    return node->pathname;
}

static void ltd_freetype_drop_face_id(ltd_freetype_context_t * ctx, FTC_FaceID face_id)
{
    ltd_ll_t * ll_p = &ctx->face_id_ll;
    face_id_node_t * node;
    LTD_LL_READ(ll_p, node) {
        if(face_id == node->pathname) {
            LTD_LOG_INFO("found face_id: %s, ref_cnt = %d", node->pathname, node->ref_cnt);
            node->ref_cnt--;
            if(node->ref_cnt == 0) {
                LTD_LOG_INFO("drop face_id: %s", node->pathname);
                ltd_ll_remove(ll_p, node);
                FTC_Manager_RemoveFaceID(ctx->cache_manager, face_id);
                free(node->pathname);
                free(node);
            }
            return;
        }
    }
}

/*-----------------
 * Cache Node Cache Callbacks
 *----------------*/

static bool cache_node_cache_create_cb(ltd_freetype_cache_node_t * node, void * user_data)
{
    ltd_freetype_context_t * ctx = ltd_freetype_get_context();

    /* Cache miss, load face */
    FT_Face face;
    FT_Error error = FT_New_Face(ctx->library, node->pathname, 0, &face);
    if(error) {
        FT_ERROR_MSG("FT_New_Face", error);
        return false;
    }

    node->ref_size = LTD_FREETYPE_OUTLINE_REF_SIZE_DEF;

    if(node->style & LTD_FREETYPE_FONT_STYLE_ITALIC) {
        ltd_freetype_italic_transform(face);
    }

    node->face = face;

    return true;
}
static void cache_node_cache_free_cb(ltd_freetype_cache_node_t * node, void * user_data)
{
    FT_Done_Face(node->face);

    if(node->glyph_cache) {
        ltd_cache_destroy(node->glyph_cache, user_data);
        node->glyph_cache = NULL;
    }
    if(node->draw_data_cache) {
        ltd_cache_destroy(node->draw_data_cache, user_data);
        node->draw_data_cache = NULL;
    }
}
static ltd_cache_compare_res_t cache_node_cache_compare_cb(const ltd_freetype_cache_node_t * lhs,
                                                          const ltd_freetype_cache_node_t * rhs)
{
    if(lhs->render_mode != rhs->render_mode) {
        return lhs->render_mode > rhs->render_mode ? 1 : -1;
    }
    if(lhs->style != rhs->style) {
        return lhs->style > rhs->style ? 1 : -1;
    }

    int32_t cmp_res = strcmp(lhs->pathname, rhs->pathname);
    if(cmp_res != 0) {
        return cmp_res > 0 ? 1 : -1;
    }

    return 0;
}

#endif /*CONFIG_USE_FREETYPE*/

/*
 * gfx.c — PCM Next UI · Platform-Independent Graphics Primitives (RGBA5551)
 *
 * Renders into a caller-supplied 800x480 RGBA5551 framebuffer with Bayer
 * dithering, bounding-box clipping, and anti-aliased bitmap font/icon blitting.
 */
#ifndef STUDIO_GFX_C
#define STUDIO_GFX_C

#include "../sys/pcm_sys.h"

static u16_ *G_FB = 0;                 /* 当前目标帧缓冲 */
static void gfx_target(u16_ *fb){ G_FB = fb; }

/* ============ 裁剪矩形(局部重绘的地基) ============
 * 🚨 问题: 场景 render 一帧 **27ms**(整页 384000 像素), 而 EQ 律动条只占 3312 像素(0.86%)。
 *   为了让它动就得 10fps 整页重画 ⇒ 约 40% CPU 花在 99% 不变的像素上。
 *   (上屏那边**早就便宜了** —— 脏行搬运只搬 30/480 行。贵的一直是 render。)
 * 💡 解法: 给 gfx 加裁剪矩形, 局部重绘 = **设好裁剪, 跑同一个 render 函数**。
 *   好处是**不复制任何绘制代码** —— 局部和整页走的是同一条路径, 不会画出两种结果。
 * 🔑 省时间的关键**不是** gfx_blend 里那句边界检查(那只省了写, 没省循环),
 *   而是**每个原语先拿自己的包围盒和裁剪框求交, 不相交就整个跳过**。 */
static int G_CX0 = 0, G_CY0 = 0, G_CX1 = SCR_W, G_CY1 = SCR_H;   /* 半开区间 [x0,x1) */
static void gfx_clip_set(int x0,int y0,int x1,int y1){
    if(x0 < 0) x0 = 0; if(y0 < 0) y0 = 0;
    if(x1 > SCR_W) x1 = SCR_W; if(y1 > SCR_H) y1 = SCR_H;
    G_CX0 = x0; G_CY0 = y0; G_CX1 = x1; G_CY1 = y1;
}
static void gfx_clip_reset(void){ G_CX0 = 0; G_CY0 = 0; G_CX1 = SCR_W; G_CY1 = SCR_H; }
static int  gfx_clip_full(void){ return G_CX0==0 && G_CY0==0 && G_CX1==SCR_W && G_CY1==SCR_H; }
/* 包围盒和裁剪框相交? 不相交 -> 调用方整个跳过 */
static int gfx_hit(int x0,int y0,int x1,int y1){
    return !(x1 <= G_CX0 || x0 >= G_CX1 || y1 <= G_CY0 || y0 >= G_CY1);
}

#define RGBA5551(r,g,b) ((u16_)((((r)>>3)<<11)|(((g)>>3)<<6)|(((b)>>3)<<1)|1u))

/* 🚨 颜色宏用法警告(2026-07-17 踩过, 查了半天):
 *   本项目的颜色宏(C_INK / R_CARD / H_AMBER ...)展开是**三个逗号分隔的值**, 不是一个值。
 *   所以**绝不能**写:   gfx_rrect(..., cond ? C_A : C_B)
 *   三元只吃到第一个值, 展开成 `cond?38:27, 50,72, 34,48` -> 参数整体错位。
 *   症状极具误导性: 只有**红分量**变化(因为只有第一个值被三元选中), 画出一片红棕,
 *   看起来像"配色错了/格式错了", 完全不指向真因。
 *   ✅ 正确写法: if(cond) gfx_rrect(..., C_A); else gfx_rrect(..., C_B);
 *   (或传单独的 r,g,b 变量) */

static void gfx_unpack(u16_ p,int*r,int*g,int*b){
    int R=(p>>11)&31, G=(p>>6)&31, B=(p>>1)&31;
    *r=(R<<3)|(R>>2); *g=(G<<3)|(G>>2); *b=(B<<3)|(B>>2);
}
/* ============ 有序抖动(治 RGBA5551 的色带) ============
 * 🚨 问题实测: 每通道只有 **32 级**(步长 8)。柔光跨度大、级差稀 ⇒ 摊成同心圆环。
 *   量法: 穿过柔光中心的一条 520px 水平线上, **只有 9 种颜色, 最长同色连段 280 像素**。
 *   40~280 像素宽的纯色块, 肉眼当然看得见一圈一圈。
 * 💊 药: 量化前按 Bayer 8×8 加一个 0..7 的位置相关偏移, 再 >>3。
 *   · 值本来就是 8 的整数倍(= 5551 能精确表示)⇒ 加 0..7 后仍落在同一级 ⇒ **纯色区不会起噪点**
 *   · 值落在两级之间 ⇒ 按比例在相邻两级间交替 ⇒ 平均值正确, 带边被打散成细密纹理
 *   代价: 一次查表 + 三次加法, 可忽略。
 * ⚠️ 必须用**屏幕坐标**做索引, 不能用循环变量 —— 否则背景缓存整块拷到别处时纹理会错位。 */
static const unsigned char G_BAYER8[64] = {
     0,32, 8,40, 2,34,10,42,   48,16,56,24,50,18,58,26,
    12,44, 4,36,14,46, 6,38,   60,28,52,20,62,30,54,22,
     3,35,11,43, 1,33, 9,41,   51,19,59,27,49,17,57,25,
    15,47, 7,39,13,45, 5,37,   63,31,55,23,61,29,53,21
};
static u16_ gfx_pack_d(int x,int y,int r,int g,int b){
    int d = G_BAYER8[((y & 7) << 3) | (x & 7)] >> 3;    /* 0..7, 与量化步长同量级 */
    r += d; if(r > 255) r = 255;
    g += d; if(g > 255) g = 255;
    b += d; if(b > 255) b = 255;
    return RGBA5551(r,g,b);
}
static void gfx_px(int x,int y,int r,int g,int b){
    if(!G_FB||x<G_CX0||x>=G_CX1||y<G_CY0||y>=G_CY1) return;
    G_FB[y*SCR_W+x] = gfx_pack_d(x,y,r,g,b);
}
/* Exact for 0 <= v <= 65534 (covers 255*255+127). Eliminates SH-4 software division __sdivsi3. */
#define GFX_DIV255(v) (((v) + 1 + ((v) >> 8)) >> 8)
/* Exact subpixel distance^2 range over 4x4 grid around corner center (cx, cy). */
static void gfx_corner_bounds(int px, int py, int cx, int cy, int *lo2, int *hi2){
    int ax0 = (px - cx)*4 - 2, ax1 = ax0 + 3;
    int ay0 = (py - cy)*4 - 2, ay1 = ay0 + 3;
    int a0 = ax0 < 0 ? -ax0 : ax0, a1 = ax1 < 0 ? -ax1 : ax1;
    int b0 = ay0 < 0 ? -ay0 : ay0, b1 = ay1 < 0 ? -ay1 : ay1;
    int maxx = a0 > a1 ? a0 : a1, maxy = b0 > b1 ? b0 : b1;
    int minx = (ax0 <= 0 && ax1 >= 0) ? 0 : (a0 < a1 ? a0 : a1);
    int miny = (ay0 <= 0 && ay1 >= 0) ? 0 : (b0 < b1 ? b0 : b1);
    *lo2 = minx*minx + miny*miny;
    *hi2 = maxx*maxx + maxy*maxy;
}
/* alpha 混合(a=0..255), 软边全靠它 */
static void gfx_blend(int x,int y,int r,int g,int b,int a){
    int br,bg,bb,ia;
    if(!G_FB||x<G_CX0||x>=G_CX1||y<G_CY0||y>=G_CY1||a<=0) return;
    if(a>=255){ G_FB[y*SCR_W+x] = gfx_pack_d(x,y,r,g,b); return; }
    ia = 255 - a;
    gfx_unpack(G_FB[y*SCR_W+x],&br,&bg,&bb);
    /* 混合结果同样要抖动 —— 柔光是一层层 blend 出来的, 只抖 gfx_px 治不了它 */
    G_FB[y*SCR_W+x] = gfx_pack_d(x,y,GFX_DIV255(r*a+br*ia),GFX_DIV255(g*a+bg*ia),GFX_DIV255(b*a+bb*ia));
}
static void gfx_rect(int x0,int y0,int w,int h,int r,int g,int b){
    int xa,xb,ya,yb,x,y;
    if(!G_FB || w<=0 || h<=0) return;
    xa = x0 < G_CX0 ? G_CX0 : x0; xb = (x0+w) > G_CX1 ? G_CX1 : (x0+w);
    ya = y0 < G_CY0 ? G_CY0 : y0; yb = (y0+h) > G_CY1 ? G_CY1 : (y0+h);
    if(xa >= xb || ya >= yb) return;
    /* Exact multiple-of-8 channels (0..248): Bayer +0..7 never alters (c+d)>>3. Safe for SH-4 u32 with alignment guard. */
    if(r>=0 && g>=0 && b>=0 && r<=248 && g<=248 && b<=248 && (((r|g|b)&7)==0)){
        u16_ px = RGBA5551(r,g,b);
        unsigned int px2 = ((unsigned int)px << 16) | (unsigned int)px;
        int cnt = xb - xa;
        for(y=ya;y<yb;y++){
            u16_ *dst = G_FB + y*SCR_W + xa;
            int rem = cnt, i = 0;
            if((((size_t)dst) & 3u) && rem > 0){ dst[i++] = px; rem--; }
            {
                unsigned int *d32 = (unsigned int *)(void *)(dst + i);
                int n32 = rem >> 1, j = 0;
                for(; j+8 <= n32; j+=8){
                    d32[j]=px2; d32[j+1]=px2; d32[j+2]=px2; d32[j+3]=px2;
                    d32[j+4]=px2; d32[j+5]=px2; d32[j+6]=px2; d32[j+7]=px2;
                }
                for(; j < n32; j++) d32[j] = px2;
                i += (n32 << 1); rem -= (n32 << 1);
            }
            if(rem) dst[i] = px;
        }
        return;
    }
    for(y=ya;y<yb;y++){
        const unsigned char *brow = G_BAYER8 + ((y & 7) << 3);
        u16_ pat[8]; u16_ *dst = G_FB + y*SCR_W; int k;
        for(k=0;k<8;k++){
            int d = brow[k] >> 3, rr = r + d, gg = g + d, bb = b + d;
            if(rr > 255) rr = 255;
            if(gg > 255) gg = 255;
            if(bb > 255) bb = 255;
            pat[k] = RGBA5551(rr,gg,bb);
        }
        for(x=xa;x<xb;x++) dst[x] = pat[x & 7];
    }
}
/* 圆角矩形, 角上 4×4 超采样抗锯齿 */
static void gfx_rrect(int x0,int y0,int w,int h,int rad,int r,int g,int b){
    int x,y,sx,sy,r2;
    if(!gfx_hit(x0,y0,x0+w,y0+h)) return;
    if(rad<1){ gfx_rect(x0,y0,w,h,r,g,b); return; }
    r2 = rad*rad*16;
    if(2*rad <= w && 2*rad <= h){
        int k;
        gfx_rect(x0+rad, y0, w-2*rad, rad, r,g,b);
        gfx_rect(x0, y0+rad, w, h-2*rad, r,g,b);
        gfx_rect(x0+rad, y0+h-rad, w-2*rad, rad, r,g,b);
        for(k=0;k<4;k++){
            int bx = (k&1) ? x0+w-rad : x0;
            int by = (k&2) ? y0+h-rad : y0;
            int cx = (k&1) ? -1 : rad;
            int cy = (k&2) ? -1 : rad;
            if(!gfx_hit(bx, by, bx+rad, by+rad)) continue;
            for(y=0;y<rad;y++) for(x=0;x<rad;x++){
                int lo2, hi2, cov=0;
                gfx_corner_bounds(x, y, cx, cy, &lo2, &hi2);
                if(hi2 <= r2){ gfx_px(bx+x, by+y, r,g,b); continue; }
                if(lo2 > r2) continue;
                for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
                    int ddx=(x*4+sx)-(cx*4+2), ddy=(y*4+sy)-(cy*4+2);
                    if(ddx*ddx+ddy*ddy <= r2) cov++;
                }
                if(cov) gfx_blend(bx+x, by+y, r,g,b, (cov*255)>>4);
            }
        }
        return;
    }
    for(y=0;y<h;y++) for(x=0;x<w;x++){
        int cx=-1,cy=-1,lo2,hi2,cov=0;
        if(x<rad&&y<rad){cx=rad;cy=rad;}
        else if(x>=w-rad&&y<rad){cx=w-rad-1;cy=rad;}
        else if(x<rad&&y>=h-rad){cx=rad;cy=h-rad-1;}
        else if(x>=w-rad&&y>=h-rad){cx=w-rad-1;cy=h-rad-1;}
        if(cx<0){ gfx_px(x0+x,y0+y,r,g,b); continue; }
        gfx_corner_bounds(x, y, cx, cy, &lo2, &hi2);
        if(hi2 <= r2){ gfx_px(x0+x,y0+y,r,g,b); continue; }
        if(lo2 > r2) continue;
        for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
            int ddx=(x*4+sx)-(cx*4+2), ddy=(y*4+sy)-(cy*4+2);
            if(ddx*ddx+ddy*ddy <= r2) cov++;
        }
        if(cov) gfx_blend(x0+x,y0+y,r,g,b,(cov*255)>>4);
    }
}
/* 圆角矩形的**最左边 sw 列** —— 用来画"贴着卡片圆角的竖条"(选中态那根红线)。
 *
 * 为什么要这个原语而不是在场景里画个 gfx_rect:
 *   直接 gfx_rect 出来的是**直角竖条**, 上下两头会戳出卡片的圆角之外;
 *   为了躲开而上下内缩(旧写法 y+18 / h-36)就变成一段**悬空的短线**, 和卡片边缘对不上。
 *   真几何是: 竖条 = (卡片圆角矩形) ∩ (最左 sw 列) ——
 *   **右边缘是直的**(x0+sw), 左边缘被圆角吃进去, 到角上自然收窄、消失。
 *
 * 🔑 覆盖率算法和 gfx_rrect **逐字一致**(同样的 4×4 超采样), 所以两者的抗锯齿边缘
 *   严丝合缝, 不会出现半透明缝或硬台阶。
 *   ⚠️ 别在场景里另抄一份这套几何 —— 抄了就会和 gfx_rrect 漂(本仓库同类教训已有多次)。 */
static void gfx_rrect_lstrip(int x0,int y0,int w,int h,int rad,int sw,int r,int g,int b){
    int x,y,sx,sy;
    if(sw > w) sw = w;
    if(sw < 1) return;
    if(!gfx_hit(x0,y0,x0+sw,y0+h)) return;
    if(rad < 1){ gfx_rect(x0,y0,sw,h,r,g,b); return; }
    for(y=0;y<h;y++) for(x=0;x<sw;x++){
        int cx=-1,cy=-1,cov=0;
        if(x<rad&&y<rad){cx=rad;cy=rad;}
        else if(x>=w-rad&&y<rad){cx=w-rad-1;cy=rad;}      /* sw 很窄时通常进不来, 但保持同构 */
        else if(x<rad&&y>=h-rad){cx=rad;cy=h-rad-1;}
        else if(x>=w-rad&&y>=h-rad){cx=w-rad-1;cy=h-rad-1;}
        if(cx<0){ gfx_px(x0+x,y0+y,r,g,b); continue; }
        for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
            int ddx=(x*4+sx)-(cx*4+2), ddy=(y*4+sy)-(cy*4+2);
            if(ddx*ddx+ddy*ddy <= rad*rad*16) cov++;
        }
        if(cov) gfx_blend(x0+x,y0+y,r,g,b,cov*255/16);
    }
}
/* 胶囊。⚠️ 圆角半径必须同时 <= w/2 和 h/2, 否则窄条(如 9px 宽的 EQ 柱)会画成畸形月牙。 */
static void gfx_pill(int x,int y,int w,int h,int r,int g,int b){
    int rad = h/2; if(rad > w/2) rad = w/2; if(rad < 1) rad = 1;
    gfx_rrect(x,y,w,h,rad,r,g,b);
}
/* 实心圆。边缘 4×4 超采样 -> 真抗锯齿(早先"柔化一档"在大圆上仍能看见台阶)。 */
static void gfx_circle(int cx,int cy,int rad,int r,int g,int b){
    int x,y,sx,sy;
    if(!gfx_hit(cx-rad-1,cy-rad-1,cx+rad+2,cy+rad+2)) return;
    int rr_in  = (rad-1)*(rad-1);
    int rr_out = (rad+1)*(rad+1);
    for(y=-rad-1;y<=rad+1;y++) for(x=-rad-1;x<=rad+1;x++){
        int d2 = x*x + y*y, cov;
        if(d2 > rr_out) continue;
        if(d2 <= rr_in){ gfx_px(cx+x,cy+y,r,g,b); continue; }
        cov = 0;
        for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
            int fx = x*4 + sx - 2, fy = y*4 + sy - 2;      /* 子像素中心(×4 定点) */
            if(fx*fx + fy*fy <= rad*rad*16) cov++;
        }
        if(cov) gfx_blend(cx+x,cy+y,r,g,b,cov*255/16);
    }
}
/* 实心三角(播放/上下曲图标用)。dir: +1 右, -1 左。用扫描线 + 边缘覆盖。 */
/* 前向声明: gfx_tri 的圆角分支要用到下面的圆角多边形填充 */
static float gsqrt_(float v);
static void  gfx_shape(const float *pts, int n, float R, int closed, int fill,
                       int r, int g, int b, int a);
/* 等腰三角形: **平的那条边在 x=cx**(竖直, 高 h, 以 cy 为中心), 尖端在 cx + dir*w。
 * rad = 三个角的圆角半径; 0 = 尖角。
 *
 * 🔴 2026-09-19 重写两次:
 *  ① 旧签名是 (cx,cy,half_h,dir), 宽度藏在 `w=(half_h-ay)*13/14` 里, 注释写"高:宽≈14:13"。
 *     但 half_h 是**半高**却当成全宽用 —— 实际画出来 2.23:1 / 2.33:1 / 2.75:1,
 *     注释说的 1.08:1 一个都没做到, **所有三角形都比设计意图窄一倍多**。
 *     ⇒ 宽度改成显式参数。藏起来的比例常数是这类 bug 的温床: 不报错、lint 看不见,
 *       只是所有用到它的图形一起变形, 而且变形得一致到像是"本来就长这样"。
 *  ② 尖角三角和 V3 的语言(卡片圆角 12~20、胶囊按钮)不搭 —— Will: "太生硬"。
 *     ⇒ 加**显式**的 rad。同样不做"按高度自动推导"那种聪明写法: 那不过是把
 *       刚拆掉的隐藏常数换个地方再藏一次。
 *
 * 实现: rad>0 走 gfx_shape 的圆角实心多边形(距离场, 自带抗锯齿)。
 *   ⚠️ gfx_shape 会把多边形**向外膨胀 rad**, 所以三个顶点必须先沿角平分线
 *     内缩 rad/sin(θ/2) —— 不缩的话圆角一大图形就跟着胀大, 而且胀得不均匀。
 *   rad<=0 走整数扫描线(逐行亚像素覆盖), 给那些圆角看不出来的小箭头省算力。 */
static void gfx_tri(int cx,int cy,int h,int w,int dir,int rad,int r,int g,int b){
    int y, hh = h/2;
    if(h <= 0 || w <= 0) return;
    if(!gfx_hit(cx - (dir<0 ? w : 0) - 2, cy-hh-2, cx + (dir>0 ? w : 0) + 3, cy+hh+3)) return;
    if(rad > 0){
        float R = (float)rad, fhh = (float)h/2.0f, fw = (float)w, sgn = (dir<0) ? -1.0f : 1.0f;
        float L = gsqrt_(fw*fw + fhh*fhh), ux = fw/L, uy = fhh/L;
        float bx = ux, by = 1.0f + uy, bl = gsqrt_(bx*bx + by*by);
        float dBack, dTip, p[6];
        if(R < 0.6f) R = 0.6f;            /* 再小的话 gfx_shape 只给 50% 覆盖 */
        bx /= bl; by /= bl;
        dBack = R / gsqrt_((1.0f - uy) / 2.0f);                  /* 后角 cosθ = uy */
        dTip  = R / gsqrt_((1.0f - (ux*ux - uy*uy)) / 2.0f);     /* 尖角 cosα = ux²-uy² */
        p[0] = (float)cx + sgn*dBack*bx;  p[1] = (float)cy - fhh + dBack*by;
        p[2] = p[0];                      p[3] = (float)cy + fhh - dBack*by;
        p[4] = (float)cx + sgn*(fw - dTip); p[5] = (float)cy;
        gfx_shape(p, 3, R, 1, 1, r, g, b, 255);
        return;
    }
    for(y = -hh; y <= hh; y++){
        int ay = y<0 ? -y : y;
        int w8 = hh ? (w * 256 * (hh - ay)) / hh : w*256;   /* 这一行的宽度, 1/256 */
        int full = w8 >> 8, frac = w8 & 255, x;
        for(x = 0; x < full; x++) gfx_blend(cx + dir*x, cy+y, r,g,b, 255);
        if(frac) gfx_blend(cx + dir*full, cy+y, r,g,b, frac);
    }
}
/* 竖直渐变背景 + 一处柔光(座舱底) */
/* ============ 背景缓存 ============
 * 台架实测(2026-08-05): 场景 render 一帧 **83ms**, 而上屏只要 8ms —— 瓶颈已经是 CPU 画。
 * 背景(整屏渐变 + 柔光圆)是这里面的大头, 而且**同一场景每帧完全一样**:
 *   渐变 = 384000 次 gfx_px(带边界检查的函数调用);柔光 = 十万量级的 gfx_blend + 一次除法。
 * 所以按参数缓存一份, 命中就直接整块拷(RAM→RAM 走缓存, 实测 768KB 只要 ~7ms 量级)。
 * 12 个参数任一变化就重算 —— 三个场景各一套参数, 切页时重算一次, 之后一直命中。 */
static u16_ g_bd_cache[SCR_W * SCR_H];
static int  g_bd_p[13];
static int  g_bd_ok = 0;

static void gfx_backdrop_compute(int r0,int g0,int b0,int r1,int g1,int b1,
                                 int glow_x,int glow_y,int glow_r,int gr,int gg,int gb,
                                 int vig);

/* vig = 暗角强度 0..255(0 关)。
 * 🎨 为什么加它: 之前的底是一块**平涂**深灰蓝, 所以不管上面排得多整齐, 整体都显得薄。
 *   暗角让画面读起来像"一块被照亮的表面"而不是"一块填充色" —— 这是感知深度最便宜的来源。
 * 💰 成本为零: 背景整块按 13 个参数缓存, 暗角在缓存里算一次, 每帧只是拷贝。 */
static void gfx_backdrop(int r0,int g0,int b0,int r1,int g1,int b1,
                         int glow_x,int glow_y,int glow_r,int gr,int gg,int gb,
                         int vig){
    int p[13], i, same = g_bd_ok;
    u16_ *dst = G_FB;
    p[0]=r0; p[1]=g0; p[2]=b0; p[3]=r1; p[4]=g1; p[5]=b1;
    p[6]=glow_x; p[7]=glow_y; p[8]=glow_r; p[9]=gr; p[10]=gg; p[11]=gb;
    p[12]=vig;
    for(i=0;i<13;i++) if(p[i]!=g_bd_p[i]){ same=0; break; }
    if(!same){
        gfx_target(g_bd_cache);
        gfx_backdrop_compute(r0,g0,b0,r1,g1,b1,glow_x,glow_y,glow_r,gr,gg,gb,vig);
        gfx_target(dst);
        for(i=0;i<13;i++) g_bd_p[i]=p[i];
        g_bd_ok = 1;
    }
    if(dst != g_bd_cache){
        /* 🚨 局部重绘时**只拷裁剪到的行** —— 这是整条链上最大的一块:
         *   整屏 768KB 的 memcpy 本身就占了 render 的大头。EQ 那 46 行只要 1/10 的量。
         * gfx 必须平台无关 —— u32 是各平台后端的 typedef, 这里用 unsigned(两平台都 32 位)。 */
        /* 🚨 必须**同时按列裁**, 不能只按行。2026-08-14 踩过:
         *   局部重绘时这里把裁剪框覆盖的那几行**整屏宽**刷回背景,
         *   而裁剪框左右两侧的东西(比如左边那块封面砖)不会被重画 ⇒ 被抹出两条横带。
         *   旧版式恰好那几行左右没东西, 所以一直没露头 —— 换个版式立刻现形。 */
        const unsigned *a = (const unsigned*)(const void*)g_bd_cache;
        unsigned *b = (unsigned*)(void*)dst;
        int y, n2 = SCR_W/2;                          /* 每行的 u32 个数 */
        int c0 = G_CX0 >> 1, c1 = (G_CX1 + 1) >> 1;   /* 裁剪框换算成 u32 列 */
        if(c0 < 0) c0 = 0; if(c1 > n2) c1 = n2;
        for(y = G_CY0; y < G_CY1; y++){
            int off = y*n2;
            for(i=c0;i+4<=c1;i+=4){ b[off+i]=a[off+i]; b[off+i+1]=a[off+i+1];
                                    b[off+i+2]=a[off+i+2]; b[off+i+3]=a[off+i+3]; }
            for(;i<c1;i++) b[off+i]=a[off+i];
        }
    }
}

static void gfx_backdrop_compute(int r0,int g0,int b0,int r1,int g1,int b1,
                         int glow_x,int glow_y,int glow_r,int gr,int gg,int gb,
                         int vig){
    int x,y;
    for(y=0;y<SCR_H;y++){
        int t = y*256/SCR_H;
        int r = r0 + (r1-r0)*t/256, g = g0 + (g1-g0)*t/256, b = b0 + (b1-b0)*t/256;
        for(x=0;x<SCR_W;x++) gfx_px(x,y,r,g,b);
    }
    /* 暗角: 先于柔光画 —— 光必须压在暗角**上面**, 否则连光心都被压暗, 白做。
     * 用两条一维衰减相乘近似椭圆暗角: 省掉逐像素开方/除法, 而且角上压得比边上重,
     * 正好是想要的("四角沉下去, 中间浮起来")。 */
    if(vig > 0){
        static int s_fx[SCR_W], s_fy[SCR_H];
        static int s_f_ok = 0;
        if(!s_f_ok){
            int i, d;
            for(i=0;i<SCR_W;i++){ d = i*2 - SCR_W; if(d<0) d=-d; s_fx[i] = d*256/SCR_W; }
            for(i=0;i<SCR_H;i++){ d = i*2 - SCR_H; if(d<0) d=-d; s_fy[i] = d*256/SCR_H; }
            s_f_ok = 1;
        }
        for(y=0;y<SCR_H;y++){
            int fy2 = s_fy[y]*s_fy[y];
            for(x=0;x<SCR_W;x++){
                int t = (s_fx[x]*s_fx[x] + fy2) >> 9;      /* 0..256 */
                int a;
                if(t > 256) t = 256;
                a = vig * t * t / 65536;                   /* 二次 ⇒ 中心大片几乎不受影响 */
                if(a > 0) gfx_blend(x, y, 0,0,4, a);
            }
        }
    }

    /* 柔光: 严格圆形 + 平滑衰减到 0。
     * ⚠️ 早先版本用 d2*100/(r*r) 量化成 0..100 -> 边界处 a 跳变留下可见方块边, 已改成
     *   基于半径的三次衰减, 且 d>=r 直接跳过。 */
    if(glow_r>0){
        /* 🚨 两处真实开销, 都是台架级的(2026-08-05 审出来):
         *   ① rr 是运行期变量 ⇒ `d2*256/rr` 每个圆内像素都要走一次**软件除法**
         *      (SH4 无整数除法指令, 编译成 __sdivsi3_i4i 的 div1 链)。home 页一帧 36 万次。
         *      改成进函数时建一张衰减表(256 项), 之后全是查表。
         *   ② 循环范围是整个外接正方形, 但圆心常在屏边 ⇒ home 26% / radio 34% 的迭代
         *      整个落在屏外, 白算一次除法再白调一次 gfx_blend, 最后被边界检查丢掉。
         *      改成先跟屏幕求交。 */
        static int   s_lut[257];          /* lut[i] = 归一化距离 i/256 处的最终 alpha */
        static int   s_lut_ok = 0;
        int rr = glow_r*glow_r;
        /* ⚠️ 索引这一步**仍然用除法**, 不要"优化"成倒数乘法。
         * 试过 recip=(256<<16)/rr 再右移: Mac 端逐像素对拍抓到 926/384000 个像素不一致
         * (倒数取整让索引偶尔差 1)。差异肉眼看不见, 但改渲染就该逐字节等价, 不含糊。
         * 真正确定的收益是下面两条, 它们按构造就是精确的: ①屏内裁剪 ②查表省掉三次方计算。 */
        int y0 = -glow_r, y1 = glow_r, x0 = -glow_r, x1 = glow_r;
        if(y0 < -glow_y)          y0 = -glow_y;             /* 跟屏幕求交 */
        if(y1 > SCR_H-1-glow_y)   y1 = SCR_H-1-glow_y;
        if(x0 < -glow_x)          x0 = -glow_x;
        if(x1 > SCR_W-1-glow_x)   x1 = SCR_W-1-glow_x;
        if(!s_lut_ok){
            int i;
            for(i=0;i<=256;i++){
                int t2 = 256 - i;                  /* i = d2/rr 归一化到 0..256 */
                int a  = t2*t2/256; a = a*t2/256;  /* 三次衰减, 与原式逐位一致 */
                s_lut[i] = a*90/256;
            }
            s_lut_ok = 1;
        }
        for(y=y0;y<=y1;y++) for(x=x0;x<=x1;x++){
            int d2=x*x+y*y, a;
            if(d2 >= rr) continue;                 /* 圆外一律不碰 */
            a = s_lut[d2*256/rr];
            if(a > 0) gfx_blend(glow_x+x,glow_y+y,gr,gg,gb,a);
        }
    }
}


/* ============ 生成式底图(按歌曲生成的抽象"封面") ============
 * 🎨 为什么要它:
 *   所有好看的播放器都是被**封面**撑起来的。AVRCP 1.3 拿不到封面(五条独立证据),
 *   我们把那块地删了 ⇒ 整页只剩文字排版, 排得再准也只是"排得准", 画面没有主体。
 *   用户 2026-08-14 明确划界: 装饰性视觉不算"假渲染"(那条铁律管的是伪造数据/冒充原厂)。
 *   ⇒ 自己生成一张抽象底图: 它不声称代表任何东西, 就是氛围。
 *
 * 🚨 性能上的关键决定: **在 100×60 上画, 再双线性放大到 800×480**。
 *   直接在全屏上做三团柔光 = 三倍于现有单团柔光的代价(现有那团 r=380 就覆盖 45 万像素),
 *   换曲时会卡出可见的停顿。缩小到 1/8 只有 6000 个像素要算,
 *   而放大这一步本身就**天然把边缘糊开** —— 想要的柔和是免费的副产品, 不是额外开销。
 *
 * 🎯 配色不随机: 六组**手挑的暗色调**, 哈希只负责选哪一组 + 团块位置。
 *   纯随机 RGB 必然出难看的组合; 选色板保证下限。
 *   所有色都压在低亮度(最亮的分量 ≤ 112), 保证上面的文字对比度不塌。 */
#define ART_W 100
#define ART_H 60
static unsigned char g_art[ART_H * ART_W * 3];
static int g_art_seed = -0x7fffffff, g_art_vig = -1;

/* 六组暗色调: 每组两个色(主/辅)。挑的是"深夜车厢里好看"的方向, 不是鲜艳。 */
static const unsigned char ART_PAL[6][6] = {
    {  30, 34, 78,   78, 30, 88 },   /* 深蓝 → 紫 */
    {  16, 54, 58,   22, 74, 92 },   /* 墨绿 → 青 */
    {  74, 28, 38,   96, 54, 28 },   /* 酒红 → 棕金 */
    {  20, 42, 84,   46, 66,112 },   /* 靛蓝 → 钢蓝 */
    {  58, 24, 74,   98, 32, 74 },   /* 深紫 → 洋红 */
    {  26, 54, 42,   86, 70, 28 }    /* 森绿 → 暗金 */
};

/* 小图上画三团, 三次衰减 —— 和柔光同一套手感, 只是分辨率低 8 倍 */
static void art_render_small(int seed){
    unsigned h = (unsigned)seed;
    const unsigned char *pal = ART_PAL[h % 6];
    int i, x, y, k;
    int bx[3], by[3], br_[3];
    const unsigned char *cols[3];
    /* 底色: 主色压到很暗, 当整张图的地 */
    for(y = 0; y < ART_H; y++) for(x = 0; x < ART_W; x++){
        int o = (y*ART_W + x)*3;
        g_art[o]   = (unsigned char)(pal[0]/3 + 8);
        g_art[o+1] = (unsigned char)(pal[1]/3 + 10);
        g_art[o+2] = (unsigned char)(pal[2]/3 + 14);
    }
    /* 三团的位置/大小由哈希推, 但**限制在合理范围**免得出现全屏一坨或者三团重合 */
    for(k = 0; k < 3; k++){
        h = h*1664525u + 1013904223u;
        bx[k]  = (int)(h >> 16) % ART_W;
        h = h*1664525u + 1013904223u;
        by[k]  = (int)(h >> 16) % ART_H;
        h = h*1664525u + 1013904223u;
        br_[k] = 34 + (int)((h >> 16) % 30);          /* 半径 34..63(小图坐标) */
        cols[k] = (k == 1) ? pal + 3 : pal;           /* 中间那团用辅色 */
    }
    for(k = 0; k < 3; k++){
        int rr = br_[k]*br_[k];
        for(y = 0; y < ART_H; y++) for(x = 0; x < ART_W; x++){
            int dx = x - bx[k], dy = (y - by[k])*2;   /* ×2: 小图是扁的, 补回圆形 */
            int d2 = dx*dx + dy*dy, t, a, o;
            if(d2 >= rr) continue;
            t = 256 - d2*256/rr;
            a = t*t/256; a = a*t/256;                 /* 三次衰减 */
            a = a*205/256;
            o = (y*ART_W + x)*3;
            for(i = 0; i < 3; i++)
                g_art[o+i] = (unsigned char)((cols[k][i]*a + g_art[o+i]*(255-a))/255);
        }
    }
}

/* 放大进背景缓存 + 暗角。整套按 (seed, vig) 缓存, 换曲才重算。 */
static void gfx_artbg(int seed, int vig){
    u16_ *dst = G_FB;
    int x, y;
    if(seed != g_art_seed || vig != g_art_vig){
        art_render_small(seed);
        gfx_target(g_bd_cache);
        for(y = 0; y < SCR_H; y++){
            int sy = y*(ART_H-1)*256/(SCR_H-1), y0 = sy >> 8, ty = sy & 255;
            int y1 = y0+1 < ART_H ? y0+1 : ART_H-1;
            for(x = 0; x < SCR_W; x++){
                int sx = x*(ART_W-1)*256/(SCR_W-1), x0 = sx >> 8, tx = sx & 255;
                int x1 = x0+1 < ART_W ? x0+1 : ART_W-1;
                const unsigned char *p00 = &g_art[(y0*ART_W+x0)*3];
                const unsigned char *p01 = &g_art[(y0*ART_W+x1)*3];
                const unsigned char *p10 = &g_art[(y1*ART_W+x0)*3];
                const unsigned char *p11 = &g_art[(y1*ART_W+x1)*3];
                int c[3], i, vx, vy, t, a;
                for(i = 0; i < 3; i++)
                    c[i] = ( p00[i]*(256-tx)*(256-ty) + p01[i]*tx*(256-ty)
                           + p10[i]*(256-tx)*ty       + p11[i]*tx*ty ) >> 16;
                /* 上下压暗带(scrim): 刊头和控件行压在底图上, 而底图的亮团位置是哈希决定的
                 * ⇒ 总有某组配色会把亮团推到刊头下面。实测组1 刊头对比度只有 **2.87:1**
                 *   (正文线 4.5, 非文字下限 3.0), 而曲名/歌手那两条有 9~14:1 很宽裕。
                 * ⇒ 只压文字真正落的上下两条, 中段一点不动 —— 底图该亮的地方仍然亮。
                 *   这也是 Apple Music 在封面上压字的标准做法, 看着就像设计过的。 */
                /* 上带: 先**满强度**盖住刊头的墨(y 52..76), 到 y=140 才淡完。
                 * 单纯线性从 y=0 淡到 116 的话, 刊头基线处只压到 31%, 实测仍只有 3.62:1。 */
                if(y < 140){ int f = (y <= 84) ? 255 : (140 - y)*255/56; int i2;
                    for(i2=0;i2<3;i2++) c[i2] = c[i2]*(255 - f*205/255)/255; }
                else if(y > 384){ int f = (y - 384)*255/96; int i2;
                    if(f > 255) f = 255;
                    for(i2=0;i2<3;i2++) c[i2] = c[i2]*(255 - f*130/255)/255; }
                if(vig > 0){                                  /* 暗角: 四角沉下去 */
                    vx = x*2 - SCR_W; if(vx < 0) vx = -vx; vx = vx*256/SCR_W;
                    vy = y*2 - SCR_H; if(vy < 0) vy = -vy; vy = vy*256/SCR_H;
                    t = (vx*vx + vy*vy) >> 9; if(t > 256) t = 256;
                    a = vig * t * t / 65536;
                    for(i = 0; i < 3; i++) c[i] = c[i]*(255-a)/255;
                }
                gfx_px(x, y, c[0], c[1], c[2]);
            }
        }
        gfx_target(dst);
        g_art_seed = seed; g_art_vig = vig;
        g_bd_ok = 0;                       /* 让普通 backdrop 下次一定重算, 两者共用同一块缓存 */
    }
    if(dst != g_bd_cache){
        const unsigned *a2 = (const unsigned*)(const void*)g_bd_cache;
        unsigned *b2 = (unsigned*)(void*)dst;
        int n2 = SCR_W/2, i;
        int c0 = G_CX0 >> 1, c1 = (G_CX1 + 1) >> 1;   /* 同上: 按列也要裁 */
        if(c0 < 0) c0 = 0; if(c1 > n2) c1 = n2;
        for(y = G_CY0; y < G_CY1; y++){
            int off = y*n2;
            for(i=c0;i+4<=c1;i+=4){ b2[off+i]=a2[off+i]; b2[off+i+1]=a2[off+i+1];
                                    b2[off+i+2]=a2[off+i+2]; b2[off+i+3]=a2[off+i+3]; }
            for(;i<c1;i++) b2[off+i]=a2[off+i];
        }
    }
}

/* 把生成图画成一块**方形封面**(而不是铺满全屏)。圆角遮罩 + 双线性放大。
 * 有了它, "左封面 + 右信息"这种经典播放器版式才成立 —— 之前封面位是空砖所以只能删掉。 */
/* gain: 亮度增益(256 = 原样)。同一张生成图当**背景**要暗(字压在上面),
 * 当**封面砖**要亮(它自己就是主角) —— 差别很大, 所以给一个增益参数而不是两套图。 */
/* ★2026-09-24 **成品缓存。** 这张图逐像素做双线性插值(约 9 万像素 × 3 通道乘法), 台架上画一次 ≈100ms,
 *   而且裁剪只在最后 gfx_px 那一步才判 —— 就算外壳只要重画一小块, 也把整张算一遍。
 *   09-18 删掉音柱时蓝牙页的 50ms 动画钩子没一起删, 于是播放中每 50ms 整张重算一次:
 *   studio 吃掉约 85% CPU, 串口上 9 级的命令轮不到, 再被别的负载一压就撞 5 秒看门狗(09-24 台架死过一次)。
 * ⇒ 同一组参数(种子 / 位置 / 尺寸 / 圆角 / 增益)只算一次, 存成打包好的像素(抖动按屏幕坐标, 位置在键里,
 *   所以贴回去和现算**逐像素相同**); 之后每帧只做裁剪后的拷贝。圆角外的像素照旧不写(和现算一样透出底下)。 */
#define ART_CACHE_PX (300 * 300)
static u16_ g_artc[ART_CACHE_PX];
static int  g_artc_key[7], g_artc_ok = 0;
static void art_tile_compute(int x0, int y0, int w, int h, int seed, int rad, int gain){
    int x, y;
    if(seed != g_art_seed){ art_render_small(seed); g_art_seed = seed; g_art_vig = -1; }
    for(y = 0; y < h; y++){
        int sy = y*(ART_H-1)*256/(h-1), yy0 = sy >> 8, ty = sy & 255;
        int yy1 = yy0+1 < ART_H ? yy0+1 : ART_H-1;
        for(x = 0; x < w; x++){
            int sx = x*(ART_W-1)*256/(w-1), xx0 = sx >> 8, tx = sx & 255;
            int xx1 = xx0+1 < ART_W ? xx0+1 : ART_W-1;
            const unsigned char *p00 = &g_art[(yy0*ART_W+xx0)*3];
            const unsigned char *p01 = &g_art[(yy0*ART_W+xx1)*3];
            const unsigned char *p10 = &g_art[(yy1*ART_W+xx0)*3];
            const unsigned char *p11 = &g_art[(yy1*ART_W+xx1)*3];
            int c[3], i;
            for(i = 0; i < 3; i++)
                c[i] = ( p00[i]*(256-tx)*(256-ty) + p01[i]*tx*(256-ty)
                       + p10[i]*(256-tx)*ty       + p11[i]*tx*ty ) >> 16;
            for(i = 0; i < 3; i++){ c[i] = c[i]*gain/256; if(c[i] > 255) c[i] = 255; }
            g_artc[y*w + x] = gfx_pack_d(x0+x, y0+y, c[0], c[1], c[2]);
        }
    }
}
static void gfx_art_tile(int x0, int y0, int w, int h, int seed, int rad, int gain){
    int x, y, ya, yb, xa, xb;
    if(!G_FB || w < 2 || h < 2 || w*h > ART_CACHE_PX) return;
    if(!g_artc_ok || g_artc_key[0] != seed || g_artc_key[1] != x0 || g_artc_key[2] != y0 || g_artc_key[3] != w
                  || g_artc_key[4] != h || g_artc_key[5] != rad || g_artc_key[6] != gain){
        art_tile_compute(x0, y0, w, h, seed, rad, gain);
        g_artc_key[0] = seed; g_artc_key[1] = x0; g_artc_key[2] = y0; g_artc_key[3] = w;
        g_artc_key[4] = h; g_artc_key[5] = rad; g_artc_key[6] = gain; g_artc_ok = 1;
    }
    /* 只走裁剪框里的那一块(和 gfx_px 的判法一致: [G_CX0,G_CX1) × [G_CY0,G_CY1)) */
    ya = G_CY0 - y0; if(ya < 0) ya = 0;
    yb = G_CY1 - y0; if(yb > h) yb = h;
    xa = G_CX0 - x0; if(xa < 0) xa = 0;
    xb = G_CX1 - x0; if(xb > w) xb = w;
    for(y = ya; y < yb; y++){
        u16_ *dst = G_FB + (y0+y)*SCR_W + x0;
        const u16_ *src = g_artc + y*w;
        int dy = y < rad ? rad - y : y >= h-rad ? y - (h-rad-1) : 0;
        for(x = xa; x < xb; x++){
            /* 圆角遮罩: 只在四个角判距离, 直边区域零开销(和原来现算版同一条判据) */
            if(dy){ int dx = x < rad ? rad - x : x >= w-rad ? x - (w-rad-1) : 0;
                    if(dx && dx*dx + dy*dy > rad*rad) continue; }
            dst[x] = src[x];
        }
    }
}

/* 串哈希 —— 换歌换图, 同一首歌永远同一张 */
static int gfx_str_seed(const char *a, const char *b){
    unsigned h = 2166136261u;
    while(a && *a){ h = (h ^ (unsigned char)*a++) * 16777619u; }
    while(b && *b){ h = (h ^ (unsigned char)*b++) * 16777619u; }
    return (int)(h & 0x7fffffff);
}

/* ============ 带整体 alpha 的变体(弹层/淡入淡出用) ============ */
/* 圆角矩形, 但整体乘一个 alpha */
static void gfx_rrect_a(int x0,int y0,int w,int h,int rad,int r,int g,int b,int a){
    int x,y,sx,sy,r2;
    if(a<=0 || !gfx_hit(x0,y0,x0+w,y0+h)) return; if(a>255) a=255;
    if(rad<1){ for(y=y0;y<y0+h;y++) for(x=x0;x<x0+w;x++) gfx_blend(x,y,r,g,b,a); return; }
    r2 = rad*rad*16;
    for(y=0;y<h;y++) for(x=0;x<w;x++){
        int cx=-1,cy=-1,lo2,hi2,cov=0;
        if(x<rad&&y<rad){cx=rad;cy=rad;}
        else if(x>=w-rad&&y<rad){cx=w-rad-1;cy=rad;}
        else if(x<rad&&y>=h-rad){cx=rad;cy=h-rad-1;}
        else if(x>=w-rad&&y>=h-rad){cx=w-rad-1;cy=h-rad-1;}
        if(cx<0){ gfx_blend(x0+x,y0+y,r,g,b,a); continue; }
        gfx_corner_bounds(x, y, cx, cy, &lo2, &hi2);
        if(hi2 <= r2){ gfx_blend(x0+x,y0+y,r,g,b,a); continue; }
        if(lo2 > r2) continue;
        for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
            int ddx=(x*4+sx)-(cx*4+2), ddy=(y*4+sy)-(cy*4+2);
            if(ddx*ddx+ddy*ddy <= r2) cov++;
        }
        if(cov) gfx_blend(x0+x,y0+y,r,g,b, (cov*a)>>4);
    }
}
/* 把一张预渲染好的图(iw×ih, 行距 iw)贴到 (x0,y0), 裁剪框内; 右侧两个角按 rad 做圆角(覆盖率算法同 gfx_rrect_a),
 *   左侧两个角不处理(唯一用户 = 贴着屏幕左沿滑出的通话面板)。主体逐像素 u16 拷贝, 不用 u32:
 *   x0 会是奇数, SH4 上未对齐的 32 位读写 = SIGBUS。只有两个角方块里的像素做混合。
 * ⚠️ 图里的抖动是按图坐标做的 —— 图停在 x0=0 时和屏幕坐标一致, 滑动中整张图连纹理一起平移。 */
static void gfx_img_rr(const u16_ *img, int iw, int ih, int x0, int y0, int rad){
    int x, y, xa, xb;
    if(!G_FB || !img) return;
    xa = x0 < G_CX0 ? G_CX0 : x0;
    xb = x0 + iw > G_CX1 ? G_CX1 : x0 + iw;
    if(xa >= xb) return;
    for(y = 0; y < ih; y++){
        int sy = y0 + y, xe = xb, cy = -1;
        u16_ *d;
        const u16_ *s;
        if(sy < G_CY0 || sy >= G_CY1) continue;
        if(y < rad) cy = rad; else if(y >= ih - rad) cy = ih - rad - 1;
        if(cy >= 0 && x0 + iw - rad < xe) xe = x0 + iw - rad;
        d = G_FB + sy*SCR_W;
        s = img + y*iw - x0;
        for(x = xa; x < xe; x++) d[x] = s[x];
        if(cy >= 0) for(x = (xe > xa ? xe : xa); x < xb; x++){
            int ix = x - x0, cx = iw - rad - 1, sx2, sy2, cov = 0, r, g, b;
            for(sy2 = 0; sy2 < 4; sy2++) for(sx2 = 0; sx2 < 4; sx2++){
                int ddx = (ix*4+sx2)-(cx*4+2), ddy = (y*4+sy2)-(cy*4+2);
                if(ddx*ddx+ddy*ddy <= rad*rad*16) cov++;
            }
            if(cov >= 16) d[x] = s[x];
            else if(cov){ gfx_unpack(s[x], &r, &g, &b); gfx_blend(x, sy, r, g, b, cov*255/16); }
        }
    }
}
static void gfx_pill_a(int x,int y,int w,int h,int r,int g,int b,int a){
    int rad=h/2; if(rad>w/2) rad=w/2; if(rad<1) rad=1;
    gfx_rrect_a(x,y,w,h,rad,r,g,b,a);
}
/* 圆角矩形描边(1px)。⚠️ 早先版本只画四条直边, 四个圆角是缺口 —— 看着像"只有左右两条线"。
 * 现在四角按 1/8 圆弧补齐。 */
static void gfx_rrect_ring(int x0,int y0,int w,int h,int rad,int r,int g,int b,int a){
    int k;
    if(a<=0 || !gfx_hit(x0,y0,x0+w,y0+h)) return;
    if(rad<1){
        for(k=0;k<w;k++){ gfx_blend(x0+k,y0,r,g,b,a); gfx_blend(x0+k,y0+h-1,r,g,b,a); }
        for(k=0;k<h;k++){ gfx_blend(x0,y0+k,r,g,b,a); gfx_blend(x0+w-1,y0+k,r,g,b,a); }
        return;
    }
    for(k=rad;k<w-rad;k++){ gfx_blend(x0+k,y0,r,g,b,a); gfx_blend(x0+k,y0+h-1,r,g,b,a); }
    for(k=rad;k<h-rad;k++){ gfx_blend(x0,y0+k,r,g,b,a); gfx_blend(x0+w-1,y0+k,r,g,b,a); }
    /* ── 四个圆角 ──────────────────────────────────────────────────────────
     * 🚨 2026-09-22 Will 报"卡片圆角有明显锯齿"。放大 8 倍 + 采样像素查出来是**两个毛病叠一起**,
     *   而且都在这一段(直边那两行是好的):
     *
     *   ① **漏点**。旧写法沿 x 走圆: `for(k=0;k<=rad;k++) plot(rad-k, rad-isqrt(r²-k²))`。
     *      rad=18 只画 19 个点, 但 1/4 圆弧长 ≈ 28px ⇒ **弧线接近竖直的那一段每隔一两像素就断一次**。
     *      实测: 卡片直边上采到 (33,41,57)=V3_LINE, 圆角弧上采到 (0,0,0) —— 描边在角上直接没了,
     *      露出填充的原始台阶, 所以那一截特别扎眼。
     *   ② **没有抗锯齿**。`gfx_blend` 是硬像素, 而隔壁的 `gfx_rrect`(填充)用的是 4×4 超采样覆盖率。
     *      两个边缘算法不一致 ⇒ 转到圆角必然对不齐。
     *      (本文件 gfx_rrect_lstrip 上方那条规矩早写了: "覆盖率算法和 gfx_rrect 逐字一致,
     *       别另抄一份这套几何" —— 这里就是没遵守的那处。)
     *
     * ✅ 改成**和 gfx_rrect 同一套 4×4 超采样**, 算的是"圆环"的覆盖率:
     *      子采样点落在 (rad-1)² < d² ≤ rad² 之间就算命中。
     *    逐像素扫描, 天生不会漏点; AA 又和填充严丝合缝。
     *    开销: 只扫四个 rad×rad 的角方块(18² ×4 ≈ 1.3k 像素 × 16 次采样), 不碰卡片主体。 */
    {
        int cx, cy, px, py, sx, sy;
        int ro2 = rad*rad*16;                       /* 外半径² (4× 子像素尺度) */
        int ri  = rad-1; int ri2 = ri*ri*16;        /* 内半径², 环厚 1px */
        for(k=0;k<4;k++){
            int bx = (k&1) ? x0+w-rad : x0;         /* 角方块左上 */
            int by = (k&2) ? y0+h-rad : y0;
            /* 🚨 圆心在**角方块内**的局部坐标。这里错过一次, 现象是"四个角朝同一个方向":
             *   右角方块从 x0+w-rad 起, 而圆心在 x0+w-1-rad ⇒ 局部 x = -1, **不是 rad-1**。
             *   写成 rad-1 等于把圆心挪了整整一个半径, 右/下两角的弧就朝反了。
             *   (和 gfx_rrect 对齐: 它在整卡坐标里用 cx=w-rad-1, 换算到角方块就是 -1。) */
            if(!gfx_hit(bx, by, bx+rad, by+rad)) continue;
            cx = (k&1) ? -1 : rad;
            cy = (k&2) ? -1 : rad;
            for(py=0;py<rad;py++) for(px=0;px<rad;px++){
                int lo2, hi2, cov=0;
                gfx_corner_bounds(px, py, cx, cy, &lo2, &hi2);
                if(hi2 <= ri2 || lo2 > ro2) continue;
                for(sy=0;sy<4;sy++) for(sx=0;sx<4;sx++){
                    int dx=(px*4+sx)-(cx*4+2), dy=(py*4+sy)-(cy*4+2);
                    int d2=dx*dx+dy*dy;
                    if(d2 <= ro2 && d2 > ri2) cov++;
                }
                if(cov) gfx_blend(bx+px, by+py, r,g,b, (a*cov)>>4);
            }
        }
    }
}
/* 水平线段(shell_icon 用): 在 (x,y) 画 len 高的竖条 */
static void gfx_blend_a(int x,int y,int len,int r,int g,int b,int a){
    int k; for(k=0;k<len;k++) gfx_blend(x,y+k,r,g,b,a);
}

/* ================= Text Rendering (External Multi-Strike .fnt + ASCII Fallback) =================
 * Loads baked multi-strike .fnt bitmaps via gfx_font_use_blob(); falls back to
 * a built-in 5x7 ASCII bitmap when no external font blob is loaded yet. */
/* ============ 图标用的小矢量光栅器(距离场) ============
 * 为什么要它: 手画的图标全是尖角硬边, 看着廉价 —— 用户拿 iMusic 的设计图对比后指出
 * 差别就是"圆润"。圆角/圆头/圆转角如果一个个手画, 既啰嗦又画不匀。
 *
 * 做法: **形状 = 骨架按半径描粗**(Minkowski 和)。
 *   coverage(p) = clamp(R + 0.5 − dist(p, 骨架))
 *   · 骨架是线段 -> 得到两端圆头的胶囊
 *   · 骨架是折线 -> 转角天然是圆的(不用算斜接)
 *   · 骨架是实心多边形(内部距离记 0)-> 得到**圆角多边形**
 *   · 边界那 1 像素的小数覆盖就是抗锯齿, 免费
 * 一个原语覆盖全部图标, 而且所有图标的圆角半径天然一致。
 *
 * 开销: 每个图标约 30×30=900 像素 × 几次浮点, 5 个图标一帧 ~5k 次 —— SH4 有 FPU, 可忽略
 * (对比: 一帧渲染本来就 27ms)。真嫌慢可以缓存成覆盖位图, 目前没必要。 */
static float gsq_(float a){ return a*a; }
static float gsqrt_(float v){                 /* 牛顿迭代, 不依赖 libm 的 sqrtf */
    float x;
    if(v <= 0.0f) return 0.0f;
    x = v > 1.0f ? v*0.5f : 1.0f;
    x = 0.5f*(x + v/x); x = 0.5f*(x + v/x);
    x = 0.5f*(x + v/x); x = 0.5f*(x + v/x);
    return x;
}
/* 点到线段的距离 */
static float gseg_(float px,float py,float ax,float ay,float bx,float by){
    float vx=bx-ax, vy=by-ay, wx=px-ax, wy=py-ay;
    float L=vx*vx+vy*vy, t;
    if(L <= 0.0001f) return gsqrt_(gsq_(wx)+gsq_(wy));
    t = (vx*wx+vy*wy)/L;
    if(t < 0.0f) t = 0.0f; else if(t > 1.0f) t = 1.0f;
    return gsqrt_(gsq_(wx-t*vx) + gsq_(wy-t*vy));
}
/* 折线/多边形描粗。pts = x0,y0,x1,y1,...; closed=1 首尾相连;
 * fill=1 则多边形内部算距离 0(得到**实心圆角多边形**), fill=0 只描边(得到圆角线条)。 */
static void gfx_shape(const float *pts, int n, float R, int closed, int fill,
                      int r, int g, int b, int a){
    int i, x, y, x0, y0, x1, y1;
    float minx=pts[0], maxx=pts[0], miny=pts[1], maxy=pts[1];
    for(i=1;i<n;i++){
        if(pts[i*2] < minx) minx = pts[i*2];
        if(pts[i*2] > maxx) maxx = pts[i*2];
        if(pts[i*2+1] < miny) miny = pts[i*2+1];
        if(pts[i*2+1] > maxy) maxy = pts[i*2+1];
    }
    x0=(int)(minx-R-1); x1=(int)(maxx+R+2);
    y0=(int)(miny-R-1); y1=(int)(maxy+R+2);
    if(!gfx_hit(x0,y0,x1,y1)) return;                 /* 裁剪外整个跳过 */
    if(x0 < G_CX0) x0 = G_CX0; if(x1 > G_CX1) x1 = G_CX1;   /* 再把循环范围收进裁剪框 */
    if(y0 < G_CY0) y0 = G_CY0; if(y1 > G_CY1) y1 = G_CY1;
    for(y=y0;y<y1;y++) for(x=x0;x<x1;x++){
        float px=(float)x+0.5f, py=(float)y+0.5f, d=1e9f, cov;
        int inside=0, cross=0, j;
        for(i=0;i<n;i++){
            int k=(i+1)%n; float dd;
            if(!closed && k==0) break;
            dd = gseg_(px,py, pts[i*2],pts[i*2+1], pts[k*2],pts[k*2+1]);
            if(dd < d) d = dd;
        }
        if(fill && closed){                    /* 奇偶规则判内部 */
            for(i=0, j=n-1; i<n; j=i++){
                float yi=pts[i*2+1], yj=pts[j*2+1], xi=pts[i*2], xj=pts[j*2];
                if((yi>py) != (yj>py) && px < (xj-xi)*(py-yi)/(yj-yi)+xi) cross=!cross;
            }
            inside = cross;
        }
        if(inside) d = 0.0f;
        cov = R + 0.5f - d;
        if(cov <= 0.0f) continue;
        if(cov > 1.0f) cov = 1.0f;
        gfx_blend(x, y, r,g,b, (int)(a*cov));
    }
}


#ifdef STUDIO_FONT_EXTERNAL
typedef struct { int cp; short w,h,xo,yo,adv,_pad; int off; } SFontGlyph;
static const SFontGlyph  *SF_G    = 0;
static const unsigned char *SF_DATA = 0;
static int SF_NG = 0, SF_ASC = 24, SF_PX = 22;
/* ★★2026-09-19 **多档字库(SFNM)** —— 解决"汉字发虚"。
 *
 * 病根不是滤波算法, 是**信息量**: 字库只烤了 24px, 而界面正文在 12~16px
 * = 缩到 0.50~0.62 倍。汉字一个字十几二十笔, 24px 下笔画就 1~2px、缝隙 1px,
 * 缩一半之后**笔画和缝隙一起变成半个像素**, 面积平均出来是一团灰。
 * 拉丁两三笔缩了还认得出 —— 所以同一行里 "Track" 看着还行、汉字发虚。
 * **24px 的字模里没有 12px 需要的信息, 换什么滤波都没用。**
 *
 * ⇒ 按界面真用的字号各烤一档, 运行时挑**最近的一档**再做最小缩放。
 *   光栅器在目标字号上直接排版时会把笔画对齐到像素网格, 这是缩放永远做不到的。
 * ⚠️ `bake_font.py` 的 --sizes 帮助文本**早就写着支持 SFNM**, 但
 *   baker 和运行时**都没实现** —— 今天第四次"文档说有、实际没有"。
 *
 * 布局: "SFNM" | u32 nstrike | nstrike × u32 偏移 | 然后是 nstrike 个完整 SFNT 块。
 * 单档 SFNT 照旧能加载(下面先认 SFNM, 认不出再按单档走)。 */
#define SF_MAXSTRIKE 8
typedef struct { const SFontGlyph *g; const unsigned char *d; int ng, asc, px; } SFStrike;
static SFStrike SF_S[SF_MAXSTRIKE];
static int SF_NS = 0;          /* 档数; 0 = 单档模式(用 SF_G/SF_DATA) */
static int SF_CUR = -1;        /* 当前选中的档 */
static int SF_ICONS = -1;      /* 图标图集所在的档(px==0); -1 = 这份字库没带图标 */
/* ★ 字库换代计数。ui.c 靠它判断"该重新量一次字体度量了"——
 * 直接比指针不行: 台架上字库缓冲是同一块静态内存, 换一份字库地址不变。 */
static int gfx_font_gen = 0;
/* ★★2026-09-28 **韩文补充档**(studio_v3_ko.fnt, magic "SFNK") —— Will: "韩语在后台慢加载, 不作为开机的必要条件"。
 *
 * v2.100 把谚文 11172 音节混烤进基础字库(40.9MB), 台架后台线程要读完整个文件(8.1 秒)才 font_ok、才进真页。
 * 现在拆成两个文件: 基础字库(= v2.99 配方, 30.8MB, 没有谚文音节)读完就 font_ok; 韩文补充库(只有 12/16/24 三档的谚文)
 * 由同一条后台线程随后再读, 读完在主线程上登记到这里(platform/font_ko.c)。
 *
 * 补充档**挂在基础库同 px 的档后面**, 不是独立的档:
 *   · gfx_glyph: 当前档里查不到 + 码位是谚文(SF_IS_HANGUL) + 当前档挂着补充档 ⇒ 到补充档里查。
 *     所有直接调 gfx_glyph 的地方(测宽 / 截断 / 换行的手写循环、pb_drawable)自动认得韩文, 和合并字库时一样。
 *   · gfx_glyph_any(跨档回退, 比如 40px 上画韩文): 每个主档连同它的补充档一起算"有没有这个字"。
 *   · 位图: 补充档字形的 off 是相对**补充档自己的数据区**的 ⇒ 取位图一律走 gfx_gbits(gl), 不再直接 SFONT_DATA + off。
 * 结果: 同一个字在"基础 + 补充"下和在 v2.100 合并字库下画出来**逐像素相同**(同字模、同档、同口径; S02 金样不变可证)。
 * 登记时先验结构(sf_supp_block + 文件尾): **任何一档结构坏(越界 / 截断 / 不是 SFNT / 没对齐)整份不挂**(评审 ①: 不许"部分挂上");
 *   结构都好再逐档验配套: 基础库里有同 px 的档、ascent 相同(不同 = 基线会歪) —— 不配套的那一档丢掉并 ‼️。
 * 基础库重新登记(gfx_font_use_blob)时补充档一并作废(字形表指针全换了)。 */
#define SF_MAXKO 4
#define SF_IS_HANGUL(cp) (((cp) >= 0xAC00 && (cp) <= 0xD7A3) || ((cp) >= 0x3131 && (cp) <= 0x318E))
static SFStrike SF_K[SF_MAXKO];
static int SF_KN = 0;                          /* 已登记的补充档数; 0 = 没有(基础库本身有谚文 / 补充库还没到 / 没有) */
static signed char SF_KMAP[SF_MAXSTRIKE];      /* 主档下标 -> 同 px 的补充档下标; -1 = 没挂 */
static void sf_kreset(void){ int i; SF_KN = 0; for(i = 0; i < SF_MAXSTRIKE; i++) SF_KMAP[i] = -1; }

static int sf_rd32(const unsigned char *b){
    return (int)((unsigned)b[0]|((unsigned)b[1]<<8)|((unsigned)b[2]<<16)|((unsigned)b[3]<<24));
}
/* 🚨🚨 2026-09-20 **字形记录表必须 4 字节对齐, 否则这一档直接拒收。**
 *
 * 血的教训(台架整整半天): 下面那句 `(const SFontGlyph*)(b+20)` 是把文件里的任意偏移
 * 直接当结构体指针用, 而 SFontGlyph 里有 32 位字段(cp / off)。
 *   · x86(Mac 模拟器) 读未对齐地址**完全正常** —— 五个页面全渲得好好的;
 *   · **SH-4 未对齐 32 位读 = SIGBUS**, 进程当场死。
 * 症状极具迷惑性: 开机 splash 一切正常(splash 不取字形), 一到 `scene -> source`
 * 碰第一个图标就没了, 日志只留一行 `‼️[安全网] 收到信号 10`。
 *
 * 两个烘焙脚本(bake_font.py / bake_icons.py)现在都补齐了, 但**补齐写在那边不算数** ——
 * 任何人换一份字库、或者哪天又写个新脚本重排索引, 这颗雷就回来了。
 * ⇒ 闸门必须在读的这一侧: 歪了就**丢掉这一档并大声报**, 让它退化成"少一档/没图标"
 *   这种看得见、查得出的故障, 而不是一个静默的 SIGBUS。 */
extern void plat_log(const char *s);          /* gfx.c 比平台层先被 include, 这里自己声明 */
static int sf_bad_align(const unsigned char *p){
    return (int)(((unsigned long)(const void *)p) & 3UL);
}
/* 解析一个 SFNT 块到 st。ok=1 */
static int sf_parse_one(const unsigned char *b, int len, SFStrike *st){
    unsigned ng, asc, px, dlen;
    if(len < 20) return 0;
    if(b[0]!='S'||b[1]!='F'||b[2]!='N'||b[3]!='T') return 0;
    ng=(unsigned)sf_rd32(b+4); asc=(unsigned)sf_rd32(b+8);
    px=(unsigned)sf_rd32(b+12); dlen=(unsigned)sf_rd32(b+16);
    if(20 + ng*20 + dlen > (unsigned)len) return 0;
    if(sf_bad_align(b+20)){                       /* ← 硬闸, 见上 */
        plat_log("\xe2\x80\xbc\xef\xb8\x8f [字库] 该档字形表没对齐(偏移%4!=0) -> 丢弃这一档;"
                 " SH-4 上读它就是 SIGBUS。重新跑 tools/bake_v3.sh\n");
        return 0;
    }
    st->g=(const SFontGlyph*)(const void*)(b+20); st->d=b+20+ng*20;
    st->ng=(int)ng; st->asc=(int)asc; st->px=(int)px;
    return 1;
}

/* 把 bake_font.py --bin 出来的整块内容交给它。返回 1 = 认得。 */
static int gfx_font_use_blob(const unsigned char *b, int len){
    unsigned ng, asc, px, dlen;
    if(!b || len < 20) return 0;
    /* ---- 多档 ---- */
    if(b[0]=='S'&&b[1]=='F'&&b[2]=='N'&&b[3]=='M'){
        int n = sf_rd32(b+4), i, k = 0;
        if(n < 1 || n > SF_MAXSTRIKE) return 0;
        if(8 + 4*n > len) return 0;
        for(i = 0; i < n; i++){
            int off = sf_rd32(b + 8 + 4*i);
            if(off < 0 || off >= len) continue;
            if(sf_parse_one(b+off, len-off, &SF_S[k])) k++;
        }
        if(!k) return 0;
        /* ★ 图标档: px==0 的那一档不是字号档, 是**图标图集**(每个图标有自己的尺寸,
         *   永远 1:1 贴, 不参与"按目标字号选最近档")。记下它的下标, 选档时跳过。 */
        SF_ICONS = -1;
        for(i = 0; i < k; i++) if(SF_S[i].px == 0){ SF_ICONS = i; break; }
        SF_NS = k; SF_CUR = (SF_ICONS == k-1 && k > 1) ? k-2 : k-1;
        sf_kreset();                             /* 基础库换了: 旧的补充档挂的是旧字形表, 作废 */
        gfx_font_gen++;
        SF_G = SF_S[SF_CUR].g; SF_DATA = SF_S[SF_CUR].d;
        SF_NG = SF_S[SF_CUR].ng; SF_ASC = SF_S[SF_CUR].asc; SF_PX = SF_S[SF_CUR].px;
        return 1;
    }
    if(b[0]!='S'||b[1]!='F'||b[2]!='N'||b[3]!='T') return 0;
    ng  =(unsigned)b[4] |((unsigned)b[5]<<8) |((unsigned)b[6]<<16) |((unsigned)b[7]<<24);
    asc =(unsigned)b[8] |((unsigned)b[9]<<8) |((unsigned)b[10]<<16)|((unsigned)b[11]<<24);
    px  =(unsigned)b[12]|((unsigned)b[13]<<8)|((unsigned)b[14]<<16)|((unsigned)b[15]<<24);
    dlen=(unsigned)b[16]|((unsigned)b[17]<<8)|((unsigned)b[18]<<16)|((unsigned)b[19]<<24);
    if(20 + ng*20 + dlen > (unsigned)len) return 0;      /* 长度对不上 = 传坏了 */
    if(sf_bad_align(b + 20)){                            /* 单档路同样拦(见 sf_parse_one) */
        plat_log("\xe2\x80\xbc\xef\xb8\x8f [字库] 单档字形表没对齐 -> 不加载(SH-4 会 SIGBUS)\n");
        return 0;
    }
    SF_G = (const SFontGlyph*)(const void*)(b + 20);
    SF_DATA = b + 20 + ng*20;
    SF_NG = (int)ng; SF_ASC = (int)asc; SF_PX = (int)px;
    SF_NS = 0;                                   /* 单档 */
    sf_kreset();                                 /* 单档字库不挂补充档 */
    gfx_font_gen++;
    return 1;
}
/* 在一档里二分查一个码位(档内按 cp 升序)。找不到返回 0。 */
static const SFontGlyph *sf_find(const SFStrike *st, int cp){
    int lo = 0, hi = st->ng - 1;
    while(lo <= hi){
        int mid = (lo+hi)/2, c = st->g[mid].cp;
        if(c == cp) return &st->g[mid];
        if(c < cp) lo = mid+1; else hi = mid-1;
    }
    return 0;
}
/* 主档 i(连同挂在它后面的补充档)里有没有 cp 的字形 */
static const SFontGlyph *sf_find_ext(int i, int cp){
    const SFontGlyph *g = sf_find(&SF_S[i], cp);
    if(!g && SF_KN > 0 && SF_KMAP[i] >= 0 && SF_IS_HANGUL(cp)) g = sf_find(&SF_K[(int)SF_KMAP[i]], cp);
    return g;
}
/* 日志: 前缀 + 数字 + 中缀 + 数字 + 后缀, 整行一次写出(台架 / 模拟器的 plat_log 按行原子)。n2 < 0 = 不打第二个数 */
static int sf_lput(char *buf, int k, const char *s){ while(s && *s && k < 250) buf[k++] = *s++; return k; }
static int sf_lnum(char *buf, int k, int n){
    char t[12]; int d = 0; unsigned u;
    if(n < 0){ if(k < 250) buf[k++] = '-'; u = 0u - (unsigned)n; } else u = (unsigned)n;
    do { t[d++] = (char)('0' + u % 10u); u /= 10u; } while(u && d < 11);
    while(d && k < 250) buf[k++] = t[--d];
    return k;
}
static void sf_logn2(const char *a, int n1, const char *b, int n2, const char *c){
    char buf[256]; int k = 0;
    k = sf_lput(buf, k, a); k = sf_lnum(buf, k, n1); k = sf_lput(buf, k, b);
    if(n2 >= 0){ k = sf_lnum(buf, k, n2); k = sf_lput(buf, k, c); }
    buf[k++] = '\n'; buf[k] = 0;
    plat_log(buf);
}
static void sf_logn(const char *a, int n, const char *b){ sf_logn2(a, n, b, -1, 0); }
/* ★2026-09-28 评审 ①: 补充库一档 SFNT 块的**结构体检**(比 sf_parse_one 严, 只给补充库用)。p = 块起点, room = 块起点到文件尾的字节数。
 *   · 头 20 字节 + ng×20 字形表 + dlen 位图全在 room 以内(先除后比, 不会因 ng×20 回绕而"放过"一个巨大的 ng);
 *   · magic = SFNT、字形表 4 字节对齐(sf_parse_one; 没对齐它自己 ‼️);
 *   · 每个字形的位图 [off, off + w×h) 落在本档位图区里、w/h 不为负(越界 = 画的时候读到别的档 / 缓冲外);
 *   · 码位严格升序(sf_find 二分查找的前提; 乱序 = 查不到字, 静默画方框)。
 *   返回这一档的末尾(相对 p 的字节数); 0 = 坏。字形表已按 4 字节对齐验过, 下面按结构体读不会 SIGBUS。 */
static int sf_supp_block(const unsigned char *p, int room, SFStrike *st){
    unsigned ng, dl, i, body;
    int prev = -1;
    if(room < 20) return 0;
    ng = (unsigned)sf_rd32(p + 4); dl = (unsigned)sf_rd32(p + 16);
    body = (unsigned)room - 20u;
    if(ng > body / 20u || dl > body - ng * 20u) return 0;
    if(!sf_parse_one(p, room, st)) return 0;
    for(i = 0; i < ng; i++){
        const SFontGlyph *g = &st->g[i];
        if(g->cp <= prev || g->w < 0 || g->h < 0 || g->off < 0 || (unsigned)g->off > dl
           || (unsigned)g->w * (unsigned)g->h > dl - (unsigned)g->off) return 0;
        prev = g->cp;
    }
    return (int)(20u + ng * 20u + dl);
}
/* ★2026-09-28 登记韩文补充库(bake_font.py --supplement 烤的 SFNK 块)。返回挂上的档数; 0 = 一档都没挂(不认 / 不配套)。
 *   ⚠️ 只在主线程调; b 这块内存登记之后不许再被改写(字形表 / 位图直接指进去, 和基础库同一条规矩)。
 *   基础库必须是多档(SFNM)且已登记。**一进来先作废已挂的补充档**(调用方交来的这块内存可能正是旧补充档指着的那块, 已经改写了)。
 *   ★评审 ①(2026-09-28): **只要有一档结构坏就整份不挂**(越界 / 截断 / 不是 SFNT / 没对齐 / 字形越界 / 档与档重叠 /
 *     文件尾对不上最后一档末尾)。以前是"坏档丢掉、其余照挂": 拷了一半的补充库挂上 12/16px、24px 被丢, 状态记成已加载、
 *     永不重试 —— 24px 的韩文一直从 16px 放大(发糊), 必须重启才好。现在返回 0 ⇒ 加载器走"不认 + 记长度"那条路,
 *     文件拷完长度一变就自动重读(platform/font_ko.c)。和基础库"绝不收残缺的"同一条规矩。
 *   结构都好、只是某一档和基础库不配套(基础库没有这个字号 / ascent 不同)的: 那一档丢掉并 ‼️, 其余照挂 —— 文件是完整的,
 *     重读也不会变, 挂上能用的那几档比一档都不挂强。 */
static int gfx_font_use_supp(const unsigned char *b, int len){
    int n, i, j, k = 0, end;
    SFStrike st[SF_MAXKO];
    int ok[SF_MAXKO];
    if(SF_KN > 0){ sf_kreset(); gfx_font_gen++; }                /* 先作废旧的(见上) */
    if(!b || len < 8 || SF_NS <= 0) return 0;
    if(b[0]!='S'||b[1]!='F'||b[2]!='N'||b[3]!='K'){
        plat_log("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充库开头不是 SFNK(不是 bake_font.py --supplement 烤的) -> 不挂\n");
        return 0;
    }
    n = sf_rd32(b+4);
    if(n < 1 || n > SF_MAXKO || 8 + 4*n > len){ sf_logn("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充库索引头坏了(说有 ", n, " 档) -> 不挂"); return 0; }
    /* ① 结构: 逐档体检, 任何一档坏 ⇒ 整份不挂(这一步不改任何状态) */
    end = 8 + 4*n;
    for(i = 0; i < n; i++){
        int off = sf_rd32(b + 8 + 4*i), e = 0;
        ok[i] = 0;
        if(off >= end && off < len && !(off & 3)) e = sf_supp_block(b + off, len - off, &st[i]);
        if(!e){
#ifdef PB_TEST_KO_PARTIAL          /* 证伪开关(tests/run.sh): 退回评审 ① 之前的"坏档丢掉、其余照挂", 场景门"截断 ⇒ 整份不挂"/"拷了一半 → 写完整"必须红 */
            continue;
#else
            sf_logn2("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充库第 ", i + 1, " 档坏了(偏移 ", off,
                     ": 越界 / 截断 / 不是 SFNT / 没对齐 / 字形越界 / 和上一档重叠) -> 整份不挂(残缺的一档都不收; 文件长度一变会重读)");
            return 0;
#endif
        }
        ok[i] = 1; end = off + e;
    }
#ifndef PB_TEST_KO_PARTIAL
    if(len != ((end + 3) & ~3)){        /* bake_font.py: 每档补齐到 4 字节, 最后一档(补齐后)正好到文件尾 */
        sf_logn2("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充库文件尾对不上最后一档末尾(文件 ", len, " 字节, 最后一档到 ", end,
                 ") -> 整份不挂(截断 / 多了东西 / 还没拷完; 文件长度一变会重读)");
        return 0;
    }
#endif
    /* ② 配套: 结构都好; 基础库没有同字号的档 / ascent 不同的那一档丢掉(‼️), 其余照挂 */
    for(i = 0; i < n; i++){
        int m = -1;
        if(!ok[i]) continue;
        for(j = 0; j < SF_NS; j++) if(j != SF_ICONS && SF_S[j].px == st[i].px){ m = j; break; }
        if(m < 0){ sf_logn("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充档 ", st[i].px, "px 在基础库里没有同字号的档 -> 丢弃(补充库和基础库不是一套)"); continue; }
        if(SF_S[m].asc != st[i].asc){
            sf_logn("\xe2\x80\xbc\xef\xb8\x8f [字库] 韩文补充档 ", st[i].px, "px 的 ascent 和基础库同档不一样 -> 丢弃(混排基线会歪; 两个文件要同一次 bake_v3.sh 烤)"); continue; }
        if(SF_KMAP[m] >= 0 || k >= SF_MAXKO) continue;          /* 同 px 重复的档: 只认第一个 */
        SF_K[k] = st[i]; SF_KMAP[m] = (signed char)k; k++;
    }
    SF_KN = k;
    if(k) gfx_font_gen++;                        /* 缓存(墨迹行 / 大写字高)按代数失效 */
    return k;
}
/* 基础库(不算补充档)里有没有 cp —— 加载器据此判断"这是旧的合并字库, 本身就有谚文, 不用读补充库" */
static int gfx_font_base_has(int cp){
    int i;
    for(i = 0; i < SF_NS; i++) if(i != SF_ICONS && sf_find(&SF_S[i], cp)) return 1;
    return 0;
}
static int gfx_font_multi(void){ return SF_NS > 0; }
static int gfx_font_supp_n(void){ return SF_KN; }
static int gfx_font_supp_px(int j){ return (j >= 0 && j < SF_KN) ? SF_K[j].px : 0; }
static int gfx_font_supp_ng(int j){ return (j >= 0 && j < SF_KN) ? SF_K[j].ng : 0; }
/* 字库概览(给日志用 —— 别再拿 SF_NG 当"字库有多少字", 那是**当前档**的)。
 * 单档模式: nstrike 报 1, px/ng 走全局。图标档 px 报 0。 */
static int gfx_font_nstrike(void){ return SF_NS > 0 ? SF_NS : 1; }
static int gfx_font_strike_px(int i){ return SF_NS > 0 ? SF_S[i].px : SF_PX; }
static int gfx_font_strike_ng(int i){ return SF_NS > 0 ? SF_S[i].ng : SF_NG; }

/* 按**目标像素高**挑最近的一档, 切换全局指针。返回该档的 px(调用方据此重算 sc16)。
 * 单档模式直接返回 SF_PX。 */
static int gfx_pick_strike(int want_px){
    int i, best = -1, bd = 1<<30;
    if(SF_NS <= 0) return SF_PX;
    for(i = 0; i < SF_NS; i++){
        int d;
        if(i == SF_ICONS) continue;          /* 图标档不是字号档, 别选到它 */
        d = SF_S[i].px - want_px; if(d < 0) d = -d;
        if(d < bd){ bd = d; best = i; }
    }
    if(best < 0) return SF_PX;
    if(best != SF_CUR){
        SF_CUR = best;
        SF_G = SF_S[best].g; SF_DATA = SF_S[best].d;
        SF_NG = SF_S[best].ng; SF_ASC = SF_S[best].asc; SF_PX = SF_S[best].px;
    }
    return SF_S[best].px;
}
#define SFONT_NG   SF_NG
#define SFONT_G    SF_G
#define SFONT_DATA SF_DATA
#define SFONT_PX   SF_PX
#define SFONT_ASC  SF_ASC
#else
/* Built-in fallback when STUDIO_FONT_EXTERNAL is not defined: relies on runtime 5x7 ASCII fallback. */
typedef struct { int cp; short w,h,xo,yo,adv,pad; int off; } SFontGlyph;
static const SFontGlyph *SF_G = 0;
static const unsigned char *SF_DATA = 0;
static int SF_NG = 0, SF_PX = 24, SF_ASC = 19, SF_NS = 0, SF_ICONS = -1, SF_CUR = -1;
typedef struct { const SFontGlyph *g; const unsigned char *d; int ng, asc, px; } SFStrike;
static SFStrike SF_S[1];
static int gfx_pick_strike(int want_px){ (void)want_px; return SF_PX; }
#define SFONT_NG   SF_NG
#define SFONT_G    SF_G
#define SFONT_DATA SF_DATA
#define SFONT_PX   SF_PX
#define SFONT_ASC  SF_ASC
#endif

/* ★2026-09-19 **所有吃 sc16 的函数都必须先过这里。**
 * 调用方的 sc16 是相对 **24px 名义字号**说的(TS(px)=px*16/24)。多档模式下要:
 *   ① 按目标像素高挑最近的一档(会切换全局字形表)
 *   ② 把 sc16 换算成**那一档的口径**
 * 漏掉任何一个吃 sc16 的函数(测宽/求基线), 它就会拿着别档的字形表算,
 * 结果是宽度和绘制对不上 —— 比糊更难查。 */
/* 重采样时的"边缘重建"增益(x/256)。256 = 不改。
 * 🚨 这两个数**不是随便调的观感旋钮**, 它们决定边缘是抗锯齿的还是硬台阶的:
 *   增益越大, 边缘像素越往 0/255 两端挤 => 抗锯齿被**削波**掉 => 放大后是楼梯边。
 *   做成宏是为了能被 tools/fontbench.c 覆盖着量, 别再靠眼睛调。 */
/* 和最近一档差多少像素以内就直接贴(不重采样)。0 = 关掉这个优化。 */
#ifndef GFX_SNAP_PX
#define GFX_SNAP_PX 1
#endif
#ifndef GFX_UP_GAIN
#define GFX_UP_GAIN 380      /* 实测最优: 24px档->30px 对原生 30px 的 RMSE
                                256/320/380/420/500/666 = 45.4/43.7/43.4/43.6/44.6/47.2
                                原来的 666 是整个区间里**最差**的一档(边缘被削成硬台阶) */
#endif
#ifndef GFX_DN_GAIN
#define GFX_DN_GAIN 300
#endif
#define SF_NOMINAL 24
static int gfx_sc(int sc16){
    int want = SF_NOMINAL * sc16 / 16;
    int spx;
    if(want < 1) want = 1;
    spx = gfx_pick_strike(want);
    if(spx <= 0) return sc16;
    /* ★★2026-09-19 **差一点点就别缩, 直接用那一档的原生尺寸 1:1 贴。**
     * 实测(tools/fontbench + 和原生光栅逐像素比): 任何重采样都追不上
     * "光栅器在目标字号上直接排"的效果 —— 缩小会把笔画削细削花, 放大会把抗锯齿
     * 削成硬台阶。而**字号差 1px 肉眼看不出来, 糊一眼就看出来**。
     * ⇒ 16px 档画 15px 的需求: 老做法缩到 15(每根笔画摊到两个像素), 新做法直接画 16。
     * 代价是版面尺寸有 ≤GFX_SNAP_PX 的误差, 但测宽/基线走的是同一条路, 自洽。 */
    if(spx - want <= GFX_SNAP_PX && want - spx <= GFX_SNAP_PX) return 16;
    sc16 = 16 * want / spx;
    return sc16 < 1 ? 1 : sc16;
}

/* ══ 图标 ══════════════════════════════════════════════════════════════
 * 🚨 **图标是图片, 不是用画图原语现搭的。**
 *   2026-09-19: 传输键的三角形因为一个和注释对不上的比例常数, 一直比设计意图窄
 *   一倍多; 上/下一曲的两个箭头只差 1px 糊成一坨; 随机图标的箭头和线是脱开的;
 *   重复图标的两条竖边放反了 —— 全是"在调用点手算几何"的同一个病根。
 *   ⇒ 图标改成**离线画好、运行时只贴**。源头是 tools/bake_icons.py 里的绘制代码
 *     (PIL 4× 超采样, 真曲线真圆角), 产物是灰度覆盖位图, 和字形走同一条贴图路径。
 *   ⇒ 好处: ① 几何错不了(所见即所得) ② 抗锯齿是光栅器给的 ③ 改图标不动 C 代码
 *          ④ 打包进同一个 .fnt, 台架部署仍然只推一个文件
 *
 * 码位用私用区 U+E000 起(见 v3_icons.h)。图标档里每个图标**各有各的尺寸**,
 * 永远 1:1 贴 —— 要别的大小就再烤一个, 不缩放(缩放正是"字发糊"那一章的教训)。 */
static const SFontGlyph *gfx_icon_glyph(int cp){
    int lo, hi;
    if(SF_ICONS < 0) return 0;
    lo = 0; hi = SF_S[SF_ICONS].ng - 1;
    while(lo <= hi){
        int mid = (lo+hi)/2, c = SF_S[SF_ICONS].g[mid].cp;
        if(c == cp) return &SF_S[SF_ICONS].g[mid];
        if(c < cp) lo = mid+1; else hi = mid-1;
    }
    return 0;
}
/* 图标的宽/高(拿不到返回 0) —— 版式要按它排, 别在场景里手写尺寸。 */
static int gfx_icon_w(int cp){ const SFontGlyph *g = gfx_icon_glyph(cp); return g ? g->w : 0; }
static int gfx_icon_h(int cp){ const SFontGlyph *g = gfx_icon_glyph(cp); return g ? g->h : 0; }
/* 以 (cx,cy) 为**图标中心**贴一张图标, 用 r,g,b 着色(图标本身只有 alpha)。 */
static void gfx_icon(int cx,int cy,int cp,int r,int g,int b){
    const SFontGlyph *gl = gfx_icon_glyph(cp);
    const unsigned char *d;
    int x0, y0, ix, iy;
    if(!gl) return;
    x0 = cx - gl->w/2; y0 = cy - gl->h/2;
    if(!gfx_hit(x0, y0, x0+gl->w, y0+gl->h)) return;
    d = SF_S[SF_ICONS].d + gl->off;
    for(iy = 0; iy < gl->h; iy++)
        for(ix = 0; ix < gl->w; ix++){
            int cov = d[iy*gl->w + ix];
            if(cov) gfx_blend(x0+ix, y0+iy, r,g,b, cov);
        }
}

/* UTF-8 -> codepoint
 * 🚨 2026-09-23 **不许越过串尾的 NUL。** 旧版看首字节就认定"这是 3 字节字", 直接读 s[1]/s[2]
 *   并返回 3 —— 串要是在多字节字中间被截断(读取端按字节截名字、手机给的不是 UTF-8、
 *   CallList 定长槽截断), 调用方 `i += 3` 就**跳过了结尾的 0**, 接着往后读缓冲外的垃圾,
 *   直到碰巧遇到一个 0 为止。电话页画的名字全来自手机的库, 这种串迟早会来。
 *   ⇒ 后续字节里一遇到 0 就停在那儿, 返回 U+FFFD(字库里没有 -> 画占位框, 看得见)。
 *   合法 UTF-8 的续字节永远不是 0, 所以对合法串结果逐字节不变(改前改后各页逐像素相同)。 */
static int gfx_utf8(const char *s,int *cp){
    unsigned char c=(unsigned char)s[0];
    int n, k;
    if(c<0x80){*cp=c;return 1;}
    n = ((c>>5)==6) ? 2 : ((c>>4)==14) ? 3 : 4;
    for(k = 1; k < n; k++) if(!s[k]){ *cp = 0xFFFD; return k; }
    if(n==2){*cp=((c&31)<<6)|(s[1]&63);return 2;}
    if(n==3){*cp=((c&15)<<12)|((s[1]&63)<<6)|(s[2]&63);return 3;}
    *cp=((c&7)<<18)|((s[1]&63)<<12)|((s[2]&63)<<6)|(s[3]&63);return 4;
}
/* 在烤好的字库里找字形(二分查找: 字库按 cp 升序) */
static const SFontGlyph *gfx_glyph(int cp){
    int lo=0, hi=SFONT_NG-1;
    if(hi < 0) return 0;              /* 字库还没加载 -> 画占位框, 别崩 */
    while(lo<=hi){
        int mid=(lo+hi)/2, c=SFONT_G[mid].cp;
        if(c==cp) return &SFONT_G[mid];
        if(c<cp) lo=mid+1; else hi=mid-1;
    }
#if defined(STUDIO_FONT_EXTERNAL)
    /* ★2026-09-28 当前档里没有 + 谚文 + 当前档挂着韩文补充档 ⇒ 到补充档里查(同 px, 同口径, 调用方什么都不用改)。
     *   取到的字形位图要走 gfx_gbits(gl) —— 它的 off 是相对补充档自己的数据区。 */
#ifndef PB_TEST_NO_KO_GLYPH                  /* 证伪开关(tests/run.sh): 拆掉这条, 场景门"gfx_glyph(김) 当前档直接查得到"必须红 */
    if(SF_KN > 0 && SF_CUR >= 0 && SF_CUR < SF_NS && SF_KMAP[SF_CUR] >= 0 && SF_IS_HANGUL(cp))
        return sf_find(&SF_K[(int)SF_KMAP[SF_CUR]], cp);
#endif
#endif
    return 0;
}
/* ★2026-09-28 字形位图的起点。字形可能来自当前档, 也可能来自挂在它后面的韩文补充档(gfx_glyph), 两者的 off 各自相对
 *   自己那一档的数据区 ⇒ **取位图一律走这里**, 别再写 SFONT_DATA + gl->off(那样补充档的字会贴出别的字的碎片)。
 *   没挂补充档时就是 SFONT_DATA + off(一次比较)。按地址区间判归属: 字形表都在同一块字库缓冲里。 */
static const unsigned char *gfx_gbits(const SFontGlyph *gl){
#if defined(STUDIO_FONT_EXTERNAL)
    if(SF_KN > 0){
        unsigned long a = (unsigned long)(const void *)gl, lo = (unsigned long)(const void *)SFONT_G;
        int j;
        if(a >= lo && a < lo + (unsigned long)SFONT_NG * sizeof(SFontGlyph)) return SFONT_DATA + gl->off;
        for(j = 0; j < SF_KN; j++){
            unsigned long k0 = (unsigned long)(const void *)SF_K[j].g;
            if(a >= k0 && a < k0 + (unsigned long)SF_K[j].ng * sizeof(SFontGlyph)) return SF_K[j].d + gl->off;
        }
    }
#endif
    return SFONT_DATA + gl->off;
}
/* ★★2026-09-19 **跨档回退**: 当前档里没有这个字, 就去别的档找。
 *
 * 为什么需要: 收字阶之后, 40px / 72px 两档为了省空间**只烤了 ASCII / 数字**
 * (它们只画电话号码和收音机频率)。万一哪天有人在那个字号上画了汉字,
 * 没有回退就是一个**方框** —— 而方框在屏幕上很容易被当成"字库坏了"。
 * 有回退的话最坏也只是那一个字是重采样的(软一点), 意思还在。
 *
 * 返回找到的字形; 同时**把全局档切到它所在的那一档**, 并通过 *sc16_out 给出
 * 该档的缩放口径。调用方画完必须调 gfx_pick_strike(want) 切回去 ——
 * 否则这一行后面的字会拿着别档的字形表算, 宽度和绘制对不上。
 * 找不到返回 0(那才画占位框)。 */
static const SFontGlyph *gfx_glyph_any(int cp, int want, int *sc16_out){
#if defined(STUDIO_FONT_EXTERNAL)
    int i, best = -1, bd = 1<<30;
    for(i = 0; i < SF_NS; i++){
        int found;
        /* 🚨 2026-09-23 图标档(px==0)不是字号档, 跳过(同 gfx_pick_strike)。
         *   以前不跳: 谁把一个图标码位(U+E0xx)当文字画, 就在这里选中图标档,
         *   下面 `16*want/SF_PX` 除以 0 —— 离线 UBSan 抓到的, 台架上是未定义行为。 */
        if(i == SF_ICONS) continue;
        /* ★2026-09-28 连同挂在这一档后面的韩文补充档一起算(40px 上画韩文 ⇒ 回退到 24px 档 + 它的补充档, 和合并字库时同一档同一口径) */
#ifndef PB_TEST_NO_KO_ANY               /* 证伪开关(tests/run.sh): 只查主档, 场景门"FS_NUM 下 gfx_glyph_any(김)"必须红 */
        found = sf_find_ext(i, cp) != 0;
#else
        found = sf_find(&SF_S[i], cp) != 0;
#endif
        if(found){
            int d = SF_S[i].px - want; if(d < 0) d = -d;
            if(d < bd){ bd = d; best = i; }
        }
    }
    if(best < 0) return 0;
    SF_CUR = best;
    SF_G = SF_S[best].g; SF_DATA = SF_S[best].d;
    SF_NG = SF_S[best].ng; SF_ASC = SF_S[best].asc; SF_PX = SF_S[best].px;
    *sc16_out = 16 * want / SF_PX;
    if(*sc16_out < 1) *sc16_out = 1;
    return gfx_glyph(cp);
#else
    (void)cp; (void)want; (void)sc16_out; return 0;
#endif
}
/* 画一行文字, 返回结束 x。scale=1 原尺寸, 2=双倍(整数放大, 覆盖度插值保持软边) */
/* 画一行文字。y = 文字顶部。scale=1 原尺寸, 2=双倍。
 * 字库里没有的字 -> 画个空心占位框(而不是静默消失, 免得"字没了"debug 半天)。 */
/* ============ 文字缩放: 从"整数倍"泛化成 1/16 定点 ============
 * 🚨 为什么(2026-08-14 用户要求"歌曲名 36px 就够了"):
 *   字库烤在 24px, 原来只支持整数倍 ⇒ 只有 24 / 48 / 72 三档。36px 落在 1 和 2 中间,
 *   以前只能重烤一份 36px 字库(多 3.9MB), 或者凑合用 48px。
 *   而放大路径本来就是**双线性重采样 + 边缘重建**(不是像素复制), 它对分数倍天然成立 ——
 *   缺的只是把 scale 从整数改成定点。
 * 📐 约定: sc16 = 16 表示 1.0×, 24 = 1.5×(36px), 32 = 2.0×, 48 = 3.0×。
 * ✅ 整数倍必须**逐像素等于**改造前的输出 —— 这是这次改造的验收判据, 已实测通过。 */
#define SC16(x) ((x)*16)
static int gfx_text_s(int x,int y,const char *s,int sc16,int r,int g,int b);
static int gfx_text(int x,int y,const char *s,int scale,int r,int g,int b){
    return gfx_text_s(x, y, s, SC16(scale), r,g,b);
}
/* ★★2026-09-19 **按大写字高垂直居中**。
 *
 * 为什么非要这个: 顶栏里标题/版本号/图标各自手调 y 常量, 量出来中心差 2~4.5px
 * (音源页齿轮比标题高 4.5px, 两个页面的标题还不在同一高度)。
 * 手调不可能对齐, 因为墨迹位置随**字号**和**有没有降部**变 ——
 * "Settings" 有 g, "Source" 没有, 同样的 y 画出来墨迹中心就差一截。
 *
 * ⇒ 用**大写字高**当基准(和排版里的 cap-height 对齐同义):
 *   取参考字形 'H', 它的墨迹是 y+yo*sc/16 .. y+(yo+h)*sc/16
 *   要把这段的中心落在 cy ⇒ y = cy - (yo + h/2)*sc/16
 * 这样同一条中心线上的文字, 不管字号多大、有没有降部, 视觉上都齐。
 *
 * ★2026-09-19 **为什么拿拉丁的 'H' 去居中汉字也是对的**(量过, 不是想当然):
 *   studio_v3.fnt 三个正文档里, 'H' 的墨迹带和汉字方块**共用同一条中心线** ——
 *     12px: 'H' 5..14 中心 9.5 | 汉字 3..16 中心 9.5
 *     16px: 'H' 7..19 中心 13  | 汉字 5..21 中心 13
 *     24px: 'H' 10..28 中心 19 | 汉字 7..31 中心 19
 *   (字体厂把两套基线对齐了。换字体要重新量 —— tools/fontbench.c 旁边那段脚本。)
 *
 * ⚠️ **这里有两个半像素, 它们互相抵消 —— 别单独"修"任何一个。**
 *   ① 本函数的 (yo + h/2) 是整数除法, 对偶数 cap 高会偏上 0.5px;
 *   ② 调用方普遍写 cy = y + H/2, 而 H 行的真中心是 y + (H-1)/2, 偏下 0.5px。
 *   合起来正好为 0。实测 54px 卡片里质心偏差 **-0.02 / 0.00 / +0.11 / 0.00**。
 *   只修其中一个, 结果会从"准"变成"差 0.5px"。
 *
 * 📊 对照: 以前手写的 cy-9 —— 那个 **-9 只对 12px 档是对的**, 却被用在 16px 的
 *   14 个调用点上(应该是 -13)。实测质心偏差 **+2.8px**, 肉眼一眼看得出来。
 *   各档的正确值: FOOT -9 / BODY -13 / TITLE -19 / NUM -32 / BIG -57
 *   —— 但**不要抄这张表**, 调 gfx_text_cy 就行, 抄表等于把 bug 换个地方再犯一次。 */
/* 🚨 2026-09-19: 这两个函数拿 'H' 当**大写字高的基准字形**, 而收字阶之后
 *   72px 那一档为了省空间只烤了数字 —— 'H' 在那一档里**不存在**, 于是它们静默
 *   退回"给个近似"的分支。症状: 收音机页的 "MHz" 跑到大数字上方去了(实测差 42px),
 *   看着像版式写错, 其实是字形查不到。⇒ 必须走跨档回退。 */
static int gfx_fb_scale(int want_px);
static int gfx_cap_y(int cy, int sc16){
    const SFontGlyph *H;
    int want = SF_NOMINAL * sc16 / 16, gsc, r;
    if(want < 1) want = 1;
    sc16 = gfx_sc(sc16); gsc = sc16;
    H = gfx_glyph('H');
    if(!H) H = gfx_glyph_any('H', want, &gsc);
    if(!H){
        if(SFONT_NG==0){ int k = gfx_fb_scale(want); return cy - (7*k)/2; }
        return cy - 8*sc16/16;
    }
    r = cy - (H->yo + H->h/2)*gsc/16;
    gfx_pick_strike(want);
    return r;
}
/* 在中心线 cy 上画一行字(x 为左边)。返回右边界, 和 gfx_text_s 一致。 */
static int gfx_text_cy(int x,int cy,const char *s,int sc16,int r,int g,int b);
/* 以 y 为绘制原点、字号 sc16 时, **大写字母墨迹的底**(≈基线)在哪。
 * 用来做"大数字 + 小单位"这类基线对齐: 两边都拿它算, 不手抄常量。 */
static int gfx_cap_bottom(int y, int sc16){
    const SFontGlyph *H;
    int want = SF_NOMINAL * sc16 / 16, gsc, r;
    if(want < 1) want = 1;
    sc16 = gfx_sc(sc16); gsc = sc16;
    H = gfx_glyph('H');
    if(!H) H = gfx_glyph_any('H', want, &gsc);    /* 见 gfx_cap_y 上面那段 */
    if(!H){
        if(SFONT_NG==0){ int k = gfx_fb_scale(want); return y + 7*k; }
        return y + 16*sc16/16;
    }
    r = y + (H->yo + H->h)*gsc/16;
    gfx_pick_strike(want);
    return r;
}
/* 把一行字的**大写字底**摆在 b 上(基线对齐)。 */
static int gfx_text_base(int x,int b,const char *s,int sc16,int r,int g,int bl);

/* Built-in minimal 5x7 ASCII bitmap fallback (used only when no .fnt blob is loaded). */
static const unsigned char GFX_ASCII_5X7[96][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08}, {0x7F,0x7F,0x7F,0x7F,0x7F}
};
static int gfx_fb_scale(int want_px){ int k = want_px / 8; return k < 1 ? 1 : (k > 8 ? 8 : k); }
static int gfx_fb_text(int x, int y, const char *s, int want_px, int r, int g, int b, int a){
    int k = gfx_fb_scale(want_px), i = 0, cp, col, row;
    while(s[i]){
        i += gfx_utf8(s + i, &cp);
        if(cp == 0x2026){
            int d;
            for(d = 0; d < 3; d++) gfx_rect(x + d*3*k, y + 6*k, k, k, r,g,b);
            x += 10 * k; continue;
        }
        if(cp == 0x00B7){ gfx_rect(x + 2*k, y + 3*k, k, k, r,g,b); x += 5*k; continue; }
        if(cp < 32 || cp > 126) cp = (cp > 0x7F) ? 127 : '?';
        {   const unsigned char *bm = GFX_ASCII_5X7[cp - 32];
            for(col = 0; col < 5; col++){
                unsigned char m = bm[col];
                for(row = 0; row < 7; row++)
                    if(m & (1u << row)){
                        int dx, dy;
                        for(dy = 0; dy < k; dy++)
                            for(dx = 0; dx < k; dx++)
                                gfx_blend(x + col*k + dx, y + row*k + dy, r,g,b, a);
                    }
            }
        }
        x += 6 * k;
    }
    return x;
}
static int gfx_fb_text_w(const char *s, int want_px){
    int k = gfx_fb_scale(want_px), i = 0, cp, w = 0;
    while(s[i]){
        i += gfx_utf8(s + i, &cp);
        if(cp == 0x2026) w += 10 * k;
        else if(cp == 0x00B7) w += 5 * k;
        else w += 6 * k;
    }
    return w;
}

static int gfx_text_s(int x,int y,const char *s,int sc16,int r,int g,int b){
    int want = SF_NOMINAL * sc16 / 16;      /* 目标像素高 —— 跨档回退时要用它挑档 */
    if(want < 1) want = 1;
    sc16 = gfx_sc(sc16);   /* 多档: 选档 + 换口径 */
    int scale = sc16 / 16;          /* 仅用于占位框/空格这些粗略量 */
    int i=0,cp;
    if(SFONT_NG==0) return gfx_fb_text(x, y, s, want, r, g, b, 255);
    while(s[i]){
        const SFontGlyph *gl;
        int gsc = sc16, fb = 0;             /* gsc = 这个字形实际用的口径 */
        i += gfx_utf8(s+i,&cp);
        if(cp==' '){ x += 6*sc16/16; continue; }
        gl = gfx_glyph(cp);
        if(!gl){ gl = gfx_glyph_any(cp, want, &gsc); fb = (gl != 0); }
        if(!gl){
            int bw = (cp>0x7f? SFONT_PX : SFONT_PX/2)*sc16/16, bh = SFONT_PX*sc16/16, k;
            for(k=0;k<bw;k++){ gfx_blend(x+k, y+2, r,g,b, 90); gfx_blend(x+k, y+bh-2, r,g,b, 90); }
            for(k=0;k<bh;k++){ gfx_blend(x, y+k, r,g,b, 90); gfx_blend(x+bw-1, y+k, r,g,b, 90); }
            x += bw + (sc16/16 ? sc16/16 : 1); continue;
        }
        /* 裁剪外的字整个跳过。
         * 🚨 光靠 gfx_blend 里的逐像素裁剪**不够**: scale>1 的路每个目标像素要做 4 次采样 + 增益,
         *   一行 10 个汉字 scale3 就是 72×72×10 ≈ 5.2 万次算完再全部丢掉。
         *   局部重绘(只重画进度条那一小条)时这笔白工比要画的东西还贵。 */
        {   int bw = gl->w*gsc/16, bh = gl->h*gsc/16;
            int bx = x + gl->xo*gsc/16, by = y + gl->yo*gsc/16;
            if(!gfx_hit(bx, by, bx+bw, by+bh)){ x += gl->adv*gsc/16; continue; } }
        if(gsc == 16){
            if(G_FB){
                int gw = gl->w, gh = gl->h;
                int x0 = x + gl->xo, y0 = y + gl->yo;
                int gxa = G_CX0 - x0, gxb = G_CX1 - x0;
                int gya = G_CY0 - y0, gyb = G_CY1 - y0;
                int gx, gy;
                const unsigned char *bits = gfx_gbits(gl);          /* ★2026-09-28 可能来自韩文补充档, 见 gfx_gbits */
                if(gxa < 0) gxa = 0; if(gxb > gw) gxb = gw;
                if(gya < 0) gya = 0; if(gyb > gh) gyb = gh;
                for(gy=gya;gy<gyb;gy++){
                    int sy = y0 + gy;
                    u16_ *dst = G_FB + sy*SCR_W;
                    const unsigned char *row = bits + gy*gw;
                    for(gx=gxa;gx<gxb;gx++){
                        int cov = row[gx];
                        if(cov){
                            int sx = x0 + gx;
                            if(cov >= 255) dst[sx] = gfx_pack_d(sx, sy, r,g,b);
                            else {
                                int br,bg,bb,ia = 255 - cov;
                                gfx_unpack(dst[sx], &br, &bg, &bb);
                                dst[sx] = gfx_pack_d(sx, sy, GFX_DIV255(r*cov+br*ia),
                                                             GFX_DIV255(g*cov+bg*ia),
                                                             GFX_DIV255(b*cov+bb*ia));
                            }
                        }
                    }
                }
            }
            x += gl->adv;
        } else if(gsc > 16){
            /* 放大文字: **双线性 + 边缘重建**, 不是像素复制。
             * 🚨 为什么不能直接复制像素(旧做法): 一个源像素变成 scale×scale 个同值像素
             *   ⇒ 24px 字库放大到 48px 就是硬邦邦的方块台阶, 用户反馈"糊/不清晰"就是这个。
             * 🔑 关键认识: 抗锯齿字模的覆盖值**不是灰度, 是亚像素边缘位置的编码**
             *   —— 边缘附近它近似一个距离场。所以:
             *     ① 双线性插值 = 在更高分辨率上重建那个距离场
             *     ② 再对 0.5 做增益 = 在新分辨率上**重新阈值化**, 把被插值抹平的边缘拉回陡峭
             *   只做①会糊(实测边缘陡峭度 41, 原生 48px 是 101);①+②做完是 111, **和原生同档**。
             * 📊 三种画法的字模我逐像素比过(见 2026-08-13 记录): 复制=方块; 双线性=软;
             *   ①+②=实心白笔画、边缘平滑, 与原生 48px 的差别只剩笔画粗细和末端细节。
             * 💰 代价: 每个目标像素 4 次采样, 只在 scale>1 时走 —— 全屏只有标题一行。 */
            int gw = gl->w, gh = gl->h;
            int ytop = gl->yo*gsc/16;                               /* 字形顶(和下面 by 一致) */
            int dw = gw*gsc/16, dh = (gl->yo+gh)*gsc/16 - ytop;    /* 🔑 底钉到 (yo+h)*gsc/16 -> 基线不再±1px抖 */
            int dx, dy;
            const unsigned char *src = gfx_gbits(gl);
            for(dy=0; dy<dh; dy++){
                /* 源坐标(1/256 定点): 目标像素中心映回源, 再减半像素对齐 */
                int sy8 = ((dy*2+1)*128*16)/gsc - 128;
                int y0 = sy8 >> 8, ty = sy8 & 255, y1;
                if(y0 < 0){ y0 = 0; ty = 0; }
                y1 = y0+1 < gh ? y0+1 : gh-1;
                if(y0 > gh-1) y0 = gh-1;
                for(dx=0; dx<dw; dx++){
                    int sx8 = ((dx*2+1)*128*16)/gsc - 128;
                    int x0 = sx8 >> 8, tx = sx8 & 255, x1, v, u;
                    if(x0 < 0){ x0 = 0; tx = 0; }
                    x1 = x0+1 < gw ? x0+1 : gw-1;
                    if(x0 > gw-1) x0 = gw-1;
                    v = ( src[y0*gw+x0]*(256-tx)*(256-ty) + src[y0*gw+x1]*tx*(256-ty)
                        + src[y1*gw+x0]*(256-tx)*ty      + src[y1*gw+x1]*tx*ty ) >> 16;
                    /* 边缘重建: 以 128 为中心做 2.6 倍增益(666/256), 然后钳位 */
                    u = 128 + (((v-128)*GFX_UP_GAIN) >> 8);
                    if(u <= 0) continue;
                    if(u > 255) u = 255;
                    gfx_blend(x+gl->xo*gsc/16+dx, y+gl->yo*gsc/16+dy, r,g,b,u);
                }
            }
            x += gl->adv*gsc/16;
        } else {
            /* 缩小文字(gsc<16): **box filter 面积平均**。双线性缩小只取相邻 2 点、跳过大量源像素
             *   ⇒ 采样不足 = 用户反馈"小字发糊"。box filter 把每个目标像素对应的**整块源区域**
             *   求平均, 一个源像素都不丢 ⇒ 缩小后仍平滑清晰。末尾轻度对比重建把发灰的边缘拉回。 */
            int gw=gl->w, gh=gl->h, dw=gw*gsc/16, dx,dy;
            int dh=(gl->yo+gh)*gsc/16 - gl->yo*gsc/16;   /* 🔑 底钉到 (yo+h)*gsc/16 -> 基线不抖(同放大分支) */
            const unsigned char *src=gfx_gbits(gl);
            int bx=x+gl->xo*gsc/16, by=y+gl->yo*gsc/16;
            if(dw<1)dw=1; if(dh<1)dh=1;
            for(dy=0;dy<dh;dy++){
                int sy0=dy*gh/dh, sy1=(dy+1)*gh/dh, sx,sy; if(sy1<=sy0)sy1=sy0+1;
                for(dx=0;dx<dw;dx++){
                    int sx0=dx*gw/dw, sx1=(dx+1)*gw/dw, sum=0,cnt=0; if(sx1<=sx0)sx1=sx0+1;
                    for(sy=sy0;sy<sy1;sy++) for(sx=sx0;sx<sx1;sx++){ sum+=src[sy*gw+sx]; cnt++; }
                    { int cov=cnt?sum/cnt:0;
                      if(cov){ cov=128+(((cov-128)*GFX_DN_GAIN)>>8); if(cov<0)cov=0; if(cov>255)cov=255;
                               gfx_blend(bx+dx, by+dy, r,g,b, cov); } }
                }
            }
            x += gl->adv*gsc/16;
        }
        /* 🚨 回退过的话必须把档切回来, 否则这一行后面的字会拿着别档的字形表算,
         *    宽度和绘制对不上 —— 那种错比糊更难查。 */
        if(fb) gfx_pick_strike(want);
    }
    (void)scale;
    return x;
}
static int gfx_text_cy(int x,int cy,const char *s,int sc16,int r,int g,int b){
    return gfx_text_s(x, gfx_cap_y(cy, sc16), s, sc16, r,g,b);
}
static int gfx_text_base(int x,int b,const char *s,int sc16,int r,int g,int bl){
    int sc = gfx_sc(sc16);
    const SFontGlyph *H = gfx_glyph('H');
    int y = H ? (b - (H->yo + H->h)*sc/16) : (b - 16*sc/16);
    return gfx_text_s(x, y, s, sc16, r,g,bl);   /* 传原 sc16, 里面自己换档 */
}
/* 文字 + 整体 alpha。
 * 🚨 2026-09-19 修: 旧版收的是"几倍"(scale)而且**根本没调 gfx_sc** ——
 *   多档字库下它就用"当前恰好是哪一档"来画, 于是弹层文字的实际字号取决于
 *   上一次别人画了什么。现在和 gfx_text_s 走同一条选档路。 */
static int gfx_text_a_s(int x,int y,const char *s,int sc16,int r,int g,int b,int a){
    int want = SF_NOMINAL * sc16 / 16;
    int i=0,cp;
    if(a<=0) return x; if(a>255) a=255;
    if(want < 1) want = 1;
    sc16 = gfx_sc(sc16);
    if(SFONT_NG==0) return gfx_fb_text(x, y, s, want, r, g, b, a);
    while(s[i]){
        const SFontGlyph *gl;
        int gsc = sc16, fb = 0;
        i += gfx_utf8(s+i,&cp);
        if(cp==' '){ x += 6*sc16/16; continue; }
        gl = gfx_glyph(cp);
        if(!gl){ gl = gfx_glyph_any(cp, want, &gsc); fb = (gl != 0); }
        if(!gl){   /* 缺字: 画占位框 —— 静默消失会让人以为是排版 bug */
            int bw=(cp>0x7f?SFONT_PX:SFONT_PX/2)*sc16/16, bh=SFONT_PX*sc16/16, k;
            for(k=0;k<bw;k++){ gfx_blend(x+k,y+2,r,g,b,a*35/100); gfx_blend(x+k,y+bh-2,r,g,b,a*35/100); }
            for(k=0;k<bh;k++){ gfx_blend(x,y+k,r,g,b,a*35/100); gfx_blend(x+bw-1,y+k,r,g,b,a*35/100); }
            x += bw + (sc16/16 ? sc16/16 : 1); continue;
        }
        {   /* 字阶收敛之后这里基本恒等于 1:1(gsc==16), 逐像素贴即可 */
            int gx,gy;
            const unsigned char *bits = gfx_gbits(gl);
            for(gy=0;gy<gl->h;gy++) for(gx=0;gx<gl->w;gx++){
                int cov = bits[gy*gl->w + gx];
                if(!cov) continue;
                gfx_blend(x+gl->xo*gsc/16+gx*gsc/16, y+gl->yo*gsc/16+gy*gsc/16, r,g,b, cov*a/255);
            }
            x += gl->adv*gsc/16;
        }
        if(fb) gfx_pick_strike(want);
    }
    return x;
}
static int gfx_text_a(int x,int y,const char *s,int scale,int r,int g,int b,int a){
    return gfx_text_a_s(x, y, s, SC16(scale), r,g,b,a);
}
/* 带 alpha 的"按大写字高居中"入口 —— 弹层里那个音量数字要用。
 * 🚨 有了它就没有理由再手写 y0+H/2-13 了(那个 -13 是 FS_BODY 的常数,
 *    却被用在 FS_TITLE 上, 实测偏低 6px, 而旁边的喇叭图标和音量条都是对的)。 */
static int gfx_text_a_cy(int x,int cy,const char *s,int sc16,int r,int g,int b,int a){
    return gfx_text_a_s(x, gfx_cap_y(cy, sc16), s, sc16, r,g,b,a);
}
static int gfx_text_w_s(const char *s,int sc16){
    int want = SF_NOMINAL * sc16 / 16;
    int i=0,cp,w=0;
    if(want < 1) want = 1;
    sc16 = gfx_sc(sc16);   /* 多档: 选档 + 换口径 */
    if(SFONT_NG==0) return gfx_fb_text_w(s, want);
    while(s[i]){
        const SFontGlyph *gl;
        int gsc = sc16, fb = 0;
        i+=gfx_utf8(s+i,&cp);
        if(cp==' '){ w += 6*sc16/16; continue; }
        gl=gfx_glyph(cp);
        /* ⚠️ 这里的回退必须和 gfx_text_s 里的**完全一样**, 否则量出来的宽和画出来的
         *    宽会分岔 —— 居中/限宽/换行全跟着错, 而且错得没有规律。 */
        if(!gl){ gl = gfx_glyph_any(cp, want, &gsc); fb = (gl != 0); }
        w += gl ? gl->adv*gsc/16
                : ((cp>0x7f?SFONT_PX:SFONT_PX/2)*sc16/16 + (sc16/16 ? sc16/16 : 1));
        if(fb) gfx_pick_strike(want);
    }
    return w;
}
static int gfx_text_w(const char *s,int scale){ return gfx_text_w_s(s, SC16(scale)); }
/* ★2026-09-23 **单个字形的墨迹行**: 扫字形位图, 返回第一行/最后一行非零像素的 y,
 * **相对 gfx_text_s 的原点 y**(已含 yo)。返回 1 = 找到; 0 = 没这个字 / 全空 / 字库还没到。
 * 为什么要它(规格 §4.8): 拨号键盘的 `*` 在 FS_TITLE 只有 8×8、墨迹中心比 cy 高 7.5px ——
 *   gfx_text_cy 按"大写字高"居中, 对 `*` `-` `·` 这种不坐在大写字高里的符号是错的。
 *   ⇒ 这类符号按**它自己的墨迹**居中: y = cy - (top+bot)/2。
 * 结果按 (cp, sc16, 字库代数) 缓存 —— 扫一次位图是几百次读, 键盘每帧要画, 别每帧扫。
 * 字库还没加载完时不缓存(开机头几帧), 否则会把"找不到"永久记住。 */
#define GFX_INK_CACHE 8
static int gfx_ink_rows(int cp, int sc16, int *top, int *bot){
    static struct { int cp, sc16, gen, top, bot; } C[GFX_INK_CACHE];
    static int nC = 0, rr = 0;
    const SFontGlyph *gl;
    int want = SF_NOMINAL * sc16 / 16, gsc, fb = 0, gen, k, yy, xx, t = -1, bo = -1;
#ifdef STUDIO_FONT_EXTERNAL
    gen = gfx_font_gen;
#else
    gen = 0;
#endif
    for(k = 0; k < nC; k++)
        if(C[k].cp == cp && C[k].sc16 == sc16 && C[k].gen == gen){ *top = C[k].top; *bot = C[k].bot; return 1; }
    if(want < 1) want = 1;
    if(SFONT_NG == 0) return 0;
    gsc = gfx_sc(sc16);                          /* 选档 + 换口径, 和 gfx_text_s 同一条路 */
    gl = gfx_glyph(cp);
    if(!gl){ gl = gfx_glyph_any(cp, want, &gsc); fb = (gl != 0); }
    if(gl){
        const unsigned char *d = gfx_gbits(gl);          /* 回退过的话 SFONT_DATA 已指向那一档; 补充档的字走 gfx_gbits */
        for(yy = 0; yy < gl->h; yy++)
            for(xx = 0; xx < gl->w; xx++)
                if(d[yy*gl->w + xx]){ if(t < 0) t = yy; bo = yy; break; }
    }
    if(fb) gfx_pick_strike(want);                /* 回退过就切回来(同 gfx_text_s) */
    if(!gl || t < 0) return 0;
    k = (nC < GFX_INK_CACHE) ? nC++ : (rr++ % GFX_INK_CACHE);
    C[k].cp = cp; C[k].sc16 = sc16; C[k].gen = gen;
    C[k].top = gl->yo*gsc/16 + t*gsc/16;         /* gsc==16(贴档)时就是 yo+t */
    C[k].bot = gl->yo*gsc/16 + bo*gsc/16;
    *top = C[k].top; *bot = C[k].bot;
    return 1;
}
/* Line-width clamping with ellipsis truncation (GFX_ELL_CJK / GFX_ELL_AUTO). */
#define GFX_ELL_CJK  0
#define GFX_ELL_AUTO 1
static const char *gfx_ell_str(int last_cp){ return last_cp < 0x80 ? "..." : "\xe2\x80\xa6"; }
/* s[0..end) 的最后一个码点(end 必须落在字符边界上); end<=0 按 CJK 处理 */
static int gfx_u8_last_cp(const char *s, int end){
    int i = end - 1, cp;
    if(end <= 0) return 0x2026;
    while(i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    gfx_utf8(s + i, &cp);
    return cp;
}
static int gfx_text_lim_e(int x,int y,const char *s,int sc16,int max_w,int ellmode,int r,int g,int b){
    int i, cp, w = 0, cut = -1, ell, sc;
    char buf[192];
    if(max_w <= 0 || gfx_text_w_s(s, sc16) <= max_w) return gfx_text_s(x,y,s,sc16,r,g,b);
    if(ellmode == GFX_ELL_AUTO || SFONT_NG == 0){
        /* 逐字累加: 保留 [0,e) 再补"按前一个字选的省略号", 放得下就继续。
         * 宽度用 gfx_text_w_s **逐字量再相加** —— 它本来就是逐字累加、没有字距调整,
         * 所以和量整段逐像素一致(包括跨档回退那条路), 又不是 O(n²)。
         * e = 去掉尾随空格后的截断点(省略号贴着字, 不隔一个空格)。 */
        char ab[256], one[5];
        int wsp = 0, e = 0, n, k, j, ee, wee;
        for(i = 0; s[i]; i = j){
            n = gfx_utf8(s + i, &cp); j = i + n;
            if(j > (int)sizeof ab - 4) break;                /* 缓冲装不下: 停在上一个字符边界 */
            for(k = 0; k < n; k++) one[k] = s[i + k];
            one[n] = 0;
            wsp += gfx_text_w_s(one, sc16);                  /* 含空格的累计宽 */
            ee = e; wee = w;
            if(cp != ' '){ ee = j; wee = wsp; }              /* 空格不推进"可截断点" */
            if(ee > 0 && wee + gfx_text_w_s(gfx_ell_str(gfx_u8_last_cp(s, ee)), sc16) > max_w) break;
            e = ee; w = wee;
        }
        for(i = 0; i < e; i++) ab[i] = s[i];
        ab[e] = 0;
        x = gfx_text_s(x, y, ab, sc16, r,g,b);
        return gfx_text_s(x, y, gfx_ell_str(gfx_u8_last_cp(s, e)), sc16, r,g,b);
    }
    /* ↓ GFX_ELL_CJK: 2026-09-23 之前 gfx_text_lim_s 的函数体, 一个字没改 */
    /* 🚨 2026-09-19 下面那个手写的测量循环直接调 gfx_glyph + 原始 sc16 ——
     * 多档模式下它会拿**当前档**的字形表按**别档的口径**算, 宽度和实际绘制对不上,
     * 表现是省略号位置忽左忽右。正是我在 gfx_sc 注释里警告的那条, 自己先踩了。
     * ⇒ 测量循环一律用换算后的 sc。(绘制仍传原 sc16, 那几个函数自己会换。) */
    sc = gfx_sc(sc16);
    ell = gfx_text_w_s("\xe2\x80\xa6", sc16);          /* … 的宽度 */
    /* 逐字累加, 找到"再加一个字就放不下省略号"的位置 */
    for(i = 0; s[i]; ){
        int adv, n = gfx_utf8(s+i, &cp);
        const SFontGlyph *gl = (cp==' ') ? 0 : gfx_glyph(cp);
        adv = (cp==' ') ? 6*sc/16
                        : (gl ? gl->adv*sc/16
                              : ((cp>0x7f?SFONT_PX:SFONT_PX/2)*sc/16 + (sc/16 ? sc/16 : 1)));
        if(w + adv + ell > max_w){ cut = i; break; }
        w += adv; i += n;
    }
    if(cut < 0) cut = i;
    if(cut > (int)sizeof buf - 4) cut = (int)sizeof buf - 4;
    for(i = 0; i < cut; i++) buf[i] = s[i];
    buf[cut] = 0;
    x = gfx_text_s(x, y, buf, sc16, r,g,b);
    return gfx_text_s(x, y, "\xe2\x80\xa6", sc16, r,g,b);
}
/* 旧入口 = CJK 模式。所有 2026-09-23 之前的调用点都走这里, 行为逐像素不变。 */
static int gfx_text_lim_s(int x,int y,const char *s,int sc16,int max_w,int r,int g,int b){
    return gfx_text_lim_e(x, y, s, sc16, max_w, GFX_ELL_CJK, r,g,b);
}

/* ★2026-09-19 **最多两行**的限宽文本。返回实际用了几行(1 或 2)。
 * 为什么要它: 曲名是播放页的**主体内容**, 一行放不下就截掉等于把信息扔了
 * ("我爱他 (我爱他轰轰烈烈最疯狂)" 在 30px 下只剩 13 个字)。
 * 而右栏中间本来就空着近 100px —— 与其留白, 不如把第二行放进去。
 * 第二行仍然放不下才截省略号(总不能无限换行, 那会把进度条挤掉)。
 * ⚠️ 不做中文断行规则(标点不能在行首那类)—— 曲名不是正文排版, 规则做进去收益低、出错面大。
 *   但**不把西文单词从中间劈开**(v2.95, 台架真屏 "…Sukisugite METS / U!"): 按宽度断的点落在一个
 *   西文单词里面, 就退回到这一行里最后一个可断处(空格, 或西文和中日文的交界); 整行就是一个超长单词才照宽度硬断。 */
/* 只量不画: 上面那个函数会用几行。
 * 🚨 为什么单独抽出来而不是"在调用处再判一次宽度": 版面要先知道块有多高才能居中,
 *   而"几行"的规则如果在两处各写一遍, 改了一处另一处就悄悄错位 —— 这里是**唯一出处**。 */
static int gfx_text_wrap2_n(const char *s,int sc16,int max_w){
    return (max_w <= 0 || gfx_text_w_s(s, sc16) <= max_w) ? 1 : 2;
}
/* 西文"词内"字符: 非空格、且在中日韩区块(U+2E80)之前 —— 拉丁 / 数字 / 希腊 / 西里尔 / 半角标点。
 * 两个词内字符之间不许断行; 空格前后、中日文前后都可以。 */
static int gfx_wordch(int cp){ return cp != ' ' && cp < 0x2E80; }
/* s[0..cut) 放得下但 s[cut] 放不下: 如果 cut 劈在西文单词中间, 返回这一行里最后一个可断处(>0), 没有就原样返回 cut */
static int gfx_wrap_backoff(const char *s, int cut){
    int i = 0, cp = 0, prev = -1, last = 0, cpn = 0;
    if(cut <= 0 || !s[cut]) return cut;
    gfx_utf8(s + cut, &cpn);
    while(i < cut){                                   /* 顺着走一遍, 记下最后一个"可断"的字符边界 */
        int n = gfx_utf8(s + i, &cp);
        if(i > 0 && !(gfx_wordch(prev) && gfx_wordch(cp))) last = i;
        prev = cp; i += n;
    }
    if(!(gfx_wordch(prev) && gfx_wordch(cpn))) return cut;   /* 本来就不在词中间 */
    return last > 0 ? last : cut;
}
/* ellmode 只管**第二行**的截断省略号(GFX_ELL_CJK / GFX_ELL_AUTO, 见 gfx_text_lim_e);
 * 第一行按宽度逐字断, 断点落在西文单词中间就退到词前(gfx_wrap_backoff); 第二行开头的空格跳过。 */
static int gfx_text_wrap2_e(int x,int y,const char *s,int sc16,int max_w,int line_h,
                            int ellmode,int r,int g,int b){
    int i, cp, w = 0, cut = -1, sc;
    char buf[192];
    if(gfx_text_wrap2_n(s, sc16, max_w) == 1){ gfx_text_s(x,y,s,sc16,r,g,b); return 1; }
    sc = gfx_sc(sc16);
    for(i = 0; s[i]; ){
        int adv, n = gfx_utf8(s+i, &cp);
        const SFontGlyph *gl = (cp==' ') ? 0 : gfx_glyph(cp);
        adv = (cp==' ') ? 6*sc/16
                        : (gl ? gl->adv*sc/16
                              : ((cp>0x7f?SFONT_PX:SFONT_PX/2)*sc/16 + (sc/16 ? sc/16 : 1)));
        if(w + adv > max_w){ cut = i; break; }
        w += adv; i += n;
    }
    if(cut <= 0) cut = i;
    if(cut > (int)sizeof buf - 2) cut = (int)sizeof buf - 2;
    cut = gfx_wrap_backoff(s, cut);
    for(i = 0; i < cut; i++) buf[i] = s[i];
    buf[cut] = 0;
    gfx_text_s(x, y, buf, sc16, r,g,b);
    { const char *t = s + cut; while(*t == ' ') t++;
      gfx_text_lim_e(x, y + line_h, t, sc16, max_w, ellmode, r,g,b); }   /* 第二行(跳过开头空格), 还长就截 */
    return 2;
}
/* 旧入口 = CJK 模式(播放页曲名等), 逐像素不变 */
static int gfx_text_wrap2_s(int x,int y,const char *s,int sc16,int max_w,int line_h,
                            int r,int g,int b){
    return gfx_text_wrap2_e(x, y, s, sc16, max_w, line_h, GFX_ELL_CJK, r,g,b);
}
static int gfx_text_lim(int x,int y,const char *s,int scale,int max_w,int r,int g,int b){
    return gfx_text_lim_s(x, y, s, SC16(scale), max_w, r,g,b);
}
/* 数字(用烤好的大号数字字模, 比例字体的数字小) */
static void gfx_num(int x,int y,int v,int digits,int scale,int r,int g,int b){
    char buf[16]; int i,p=1;
    for(i=1;i<digits;i++) p*=10;
    for(i=0;i<digits;i++){ buf[i]='0'+((v/p)%10); p/=10; }
    buf[digits]=0;
    gfx_text(x,y,buf,scale,r,g,b);
}

#endif /* STUDIO_GFX_C */

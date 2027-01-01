#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct { char *id; char *label; MmdSpan span, id_span, label_span; } AxisTmp;
typedef struct { size_t axis_index; double value; MmdSpan value_span, axis_name_span; char *axis_name; } ValueTmp;
typedef struct { char *id; char *label; MmdSpan span, id_span, label_span, close_span; MmdRadarValueKind value_kind; ValueTmp *values; size_t value_count, value_cap; } CurveTmp;

static int is_alnum(char c){ return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'); }
static int is_id_start(char c){ return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'; }
static int is_id_char(char c){ return is_alnum(c)||c=='_'||c=='-'; }
static int is_sp(char c){ return c==' '||c==9; }
static size_t line_end_at(const MmdChartParser *p, size_t at){ return mmd_chart_line_end_at(p, at); }
static size_t skip_comment(const MmdChartParser *p, size_t at){ if(at+1<p->len && p->s[at]=='%' && p->s[at+1]=='%'){ while(at<p->len && p->s[at]!=10 && p->s[at]!=13) at++; } return at; }
static int directive_comment(const MmdChartParser *p, size_t at){ return at+2<p->len && p->s[at]=='%' && p->s[at+1]=='%' && p->s[at+2]=='{'; }
static MmdStatus fail(MmdChartParser *p, MmdStatus st, size_t b, size_t e, const char *m){ return mmd_chart_fail(p, st, b, e, m); }
static MmdStatus skip_blank(MmdChartParser *p){ while(p->pos<p->len){ while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; if(p->pos>=p->len) break; if(p->pos+1<p->len && p->s[p->pos]=='%' && p->s[p->pos+1]=='%'){ if(directive_comment(p,p->pos)) return fail(p,MMD_UNSUPPORTED,p->pos,line_end_at(p,p->pos),"unsupported directive"); p->pos=skip_comment(p,p->pos); continue; } if(p->s[p->pos]==10||p->s[p->pos]==13){ mmd_chart_skip_line(p); continue; } break; } return MMD_OK; }
static int id_boundary(const MmdChartParser *p, size_t at){ return at>=p->len || !is_id_char(p->s[at]); }
static int starts_keyword(const MmdChartParser *p, size_t at, const char *lit){ size_t n=strlen(lit); if(!mmd_chart_starts_with_at(p,at,lit)) return 0; return id_boundary(p,at+n); }
static MmdStatus parse_id(MmdChartParser *p, char **out, MmdSpan *span){ size_t b=p->pos; if(b>=p->len || !is_id_start(p->s[b])) return fail(p,MMD_SYNTAX,b,b,"invalid id"); size_t e=b+1; while(e<p->len && is_id_char(p->s[e])) e++; if(e-b > MMD_MAX_ID_BYTES) return fail(p,MMD_LIMIT,b,e,"id too long"); char *id=(char*)malloc(e-b+1); if(!id) return fail(p,MMD_NO_MEMORY,0,0,"out of memory"); memcpy(id,p->s+b,e-b); id[e-b]=0; *out=id; span->begin=b; span->end=e; p->pos=e; return MMD_OK; }
static MmdStatus parse_quoted(MmdChartParser *p, char **out, MmdSpan *span){ size_t b=p->pos; if(b>=p->len) return fail(p,MMD_SYNTAX,b,b,"missing label"); char q=p->s[b]; if(q!='"' && q!='\'') return fail(p,MMD_SYNTAX,b,b,"invalid label"); size_t i=b+1, decoded=0; while(i<p->len){ char c=p->s[i]; if(c==10||c==13) break; if(c=='\\' && i+1<p->len){ char d=p->s[i+1]; if(d==q || d=='\\'){ decoded++; i+=2; continue; } decoded += 2; i += 2; continue; } if(c==q){ size_t e=i+1; if(decoded > MMD_MAX_LABEL_BYTES) return fail(p,MMD_LIMIT,b,e,"label too long"); char *o=(char*)malloc(decoded+1); if(!o) return fail(p,MMD_NO_MEMORY,0,0,"out of memory"); size_t j=0; for(size_t k=b+1;k<i;k++){ char x=p->s[k]; if(x=='\\' && k+1<i){ char y=p->s[k+1]; if(y==q || y=='\\'){ o[j++]=y; k++; continue; } } o[j++]=x; } o[j]=0; *out=o; span->begin=b; span->end=e; p->pos=e; return MMD_OK; } decoded++; i++; } return fail(p,MMD_SYNTAX,b,line_end_at(p,b),"unclosed label"); }
static MmdStatus parse_label(MmdChartParser *p, char **label, MmdSpan *label_span){ *label=NULL; label_span->begin=label_span->end=0; size_t save=p->pos; while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; if(p->pos<p->len && p->s[p->pos]=='['){ p->pos++; while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; MmdStatus st=parse_quoted(p,label,label_span); if(st!=MMD_OK) return st; while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; if(p->pos>=p->len || p->s[p->pos]!=']'){ free(*label); *label=NULL; return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"unclosed label bracket"); } p->pos++; return MMD_OK; } p->pos=save; return MMD_OK; }
/* RADAR_APPEND */
static int radar_keyword_at(const MmdChartParser *p, size_t at, const char *lit) { size_t n=strlen(lit); if(at+n>p->len) return 0; if(memcmp(p->s+at,lit,n)!=0) return 0; if(at+n<p->len && is_id_char(p->s[at+n])) return 0; return 1; }
static size_t radar_value_token_end(const MmdChartParser *p, size_t at) { if(at<p->len && (p->s[at]=='-'||p->s[at]=='+')) at++; while(at<p->len && (p->s[at]=='.'||(p->s[at]>='0'&&p->s[at]<='9'))) at++; return at; }
static MmdStatus radar_skip_brace_spaces(MmdChartParser *p) { while(p->pos<p->len) { while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; if(p->pos>=p->len) break; if(p->pos+1<p->len && p->s[p->pos]=='%' && p->s[p->pos+1]=='%') { if(directive_comment(p,p->pos)) return fail(p,MMD_UNSUPPORTED,p->pos,line_end_at(p,p->pos),"unsupported directive"); p->pos=skip_comment(p,p->pos); continue; } if(p->s[p->pos]==10||p->s[p->pos]==13) { mmd_chart_skip_line(p); continue; } break; } return MMD_OK; }
static MmdStatus radar_finish_line(MmdChartParser *p, size_t line_end) { while(p->pos<line_end && is_sp(p->s[p->pos])) p->pos++; if(p->pos+1<line_end && p->s[p->pos]=='%' && p->s[p->pos+1]=='%') { if(directive_comment(p,p->pos)) return fail(p,MMD_UNSUPPORTED,p->pos,line_end,"unsupported directive"); p->pos=skip_comment(p,p->pos); } while(p->pos<line_end && is_sp(p->s[p->pos])) p->pos++; if(p->pos<line_end) return fail(p,MMD_SYNTAX,p->pos,line_end,"extra text"); p->pos=line_end; return MMD_OK; }
static MmdStatus radar_parse_decimal(MmdChartParser *p, size_t b, size_t e, double *out) { if(b>=e) return fail(p,MMD_SYNTAX,b,line_end_at(p,b),"invalid number"); MmdStatus st=mmd_chart_parse_decimal(p,b,e,out); if(st!=MMD_OK) return fail(p,st,b,e,"invalid number"); return MMD_OK; }
static MmdStatus radar_parse_uint32(MmdChartParser *p, size_t b, size_t e, uint32_t *out) { if(b>=e) return fail(p,MMD_SYNTAX,b,line_end_at(p,b),"invalid ticks"); uint64_t v=0; for(size_t i=b;i<e;i++) { char c=p->s[i]; if(c<'0'||c>'9') return fail(p,MMD_SYNTAX,b,e,"invalid ticks"); uint32_t d=(uint32_t)(c-'0'); if(v > (UINT32_MAX - d) / 10) return fail(p,MMD_LIMIT,b,e,"ticks too large"); v=v*10+d; } if(v>32) return fail(p,MMD_LIMIT,b,e,"ticks too large"); *out=(uint32_t)v; return MMD_OK; }
static MmdStatus radar_parse_bool(MmdChartParser *p, int *out) { if(radar_keyword_at(p,p->pos,"true")) { p->pos+=4; *out=1; return MMD_OK; } if(radar_keyword_at(p,p->pos,"false")) { p->pos+=5; *out=0; return MMD_OK; } return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"invalid boolean"); }
static MmdStatus radar_parse_graticule(MmdChartParser *p, MmdRadarGraticule *out) { if(radar_keyword_at(p,p->pos,"circle")) { p->pos+=6; *out=MMD_RADAR_GRATICULE_CIRCLE; return MMD_OK; } if(radar_keyword_at(p,p->pos,"polygon")) { p->pos+=7; *out=MMD_RADAR_GRATICULE_POLYGON; return MMD_OK; } return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"invalid graticule"); }
static MmdStatus radar_parse_header(MmdChartParser *p) { size_t at=p->pos; if(radar_keyword_at(p,at,"radar-beta")) at+=10; else if(radar_keyword_at(p,at,"radar")) at+=5; else return fail(p,MMD_SYNTAX,at,line_end_at(p,at),"invalid radar header"); while(at<p->len && is_sp(p->s[at])) at++; if(at<p->len && p->s[at]==':') at++; while(at<p->len && is_sp(p->s[at])) at++; if(at<p->len) { if(p->s[at]==10||p->s[at]==13) {} else if(at+1<p->len && p->s[at]=='%' && p->s[at+1]=='%') {} else return fail(p,MMD_SYNTAX,at,line_end_at(p,at),"extra header text"); } p->pos=at; return MMD_OK; }
/* RADAR_APPEND2 */
static int axis_exists(const AxisTmp *a, size_t n, const char *id) { for(size_t i=0;i<n;i++) if(a[i].id && strcmp(a[i].id,id)==0) return 1; return 0; }
static MmdStatus add_axis(MmdChartParser *p, AxisTmp **axes, size_t *n, size_t *cap, char *id, char *label, MmdSpan span, MmdSpan id_span, MmdSpan label_span) { if(*n>=MMD_MAX_RADAR_AXES){ free(id); free(label); return fail(p,MMD_LIMIT,span.begin,span.end,"too many axes"); } if(*n==*cap){ size_t nc=*cap?*cap*2:8; if(nc>MMD_MAX_RADAR_AXES) nc=MMD_MAX_RADAR_AXES; AxisTmp *t=(AxisTmp*)realloc(*axes,nc*sizeof(*t)); if(!t){ free(id); free(label); return fail(p,MMD_NO_MEMORY,0,0,"out of memory"); } *axes=t; *cap=nc; } (*axes)[*n].id=id; (*axes)[*n].label=label; (*axes)[*n].span=span; (*axes)[*n].id_span=id_span; (*axes)[*n].label_span=label_span; (*n)++; return MMD_OK; }
static MmdStatus parse_axis(MmdChartParser *p, AxisTmp **axes, size_t *axis_count, size_t *axis_cap) { size_t line_end=line_end_at(p,p->pos); p->pos += 4; while(1){ while(p->pos<line_end && is_sp(p->s[p->pos])) p->pos++; char *id=NULL; MmdSpan id_span={0,0}; MmdStatus st=parse_id(p,&id,&id_span); if(st!=MMD_OK) return st; char *label=NULL; MmdSpan label_span={0,0}; st=parse_label(p,&label,&label_span); if(st!=MMD_OK){ free(id); return st; } if(axis_exists(*axes,*axis_count,id)){ free(id); free(label); return fail(p,MMD_SYNTAX,id_span.begin,id_span.end,"duplicate axis id"); } MmdSpan span; span.begin=id_span.begin; span.end=p->pos; st=add_axis(p,axes,axis_count,axis_cap,id,label,span,id_span,label_span); if(st!=MMD_OK) return st; while(p->pos<line_end && is_sp(p->s[p->pos])) p->pos++; if(p->pos<line_end && p->s[p->pos]==','){ p->pos++; continue; } break; } return radar_finish_line(p,line_end); }
/* RADAR_APPEND3 */
static void free_curve_tmp(CurveTmp *c){ if(!c) return; free(c->id); free(c->label); for(size_t i=0;i<c->value_count;i++) free(c->values[i].axis_name); free(c->values); }
static int curve_exists(const CurveTmp *c,size_t n,const char *id){ for(size_t i=0;i<n;i++) if(c[i].id && strcmp(c[i].id,id)==0) return 1; return 0; }
static MmdStatus add_curve_value(MmdChartParser *p,CurveTmp *c,size_t *total_values,size_t axis_index,double value,MmdSpan value_span,MmdSpan axis_name_span,char *axis_name){ if(*total_values>=MMD_MAX_RADAR_VALUES){ free(axis_name); return fail(p,MMD_LIMIT,value_span.begin,value_span.end,"too many radar values"); } if(c->value_count==c->value_cap){ size_t nc=c->value_cap?c->value_cap*2:8; ValueTmp *t=(ValueTmp*)realloc(c->values,nc*sizeof(*t)); if(!t){ free(axis_name); return fail(p,MMD_NO_MEMORY,0,0,"out of memory"); } c->values=t; c->value_cap=nc; } c->values[c->value_count].axis_index=axis_index; c->values[c->value_count].value=value; c->values[c->value_count].value_span=value_span; c->values[c->value_count].axis_name_span=axis_name_span; c->values[c->value_count].axis_name=axis_name; c->value_count++; (*total_values)++; return MMD_OK; }
static MmdStatus parse_decimal_token(MmdChartParser *p,double *out,MmdSpan *span){ size_t b=p->pos; size_t e=radar_value_token_end(p,b); if(e==b) return fail(p,MMD_SYNTAX,b,line_end_at(p,b),"invalid number"); double v; MmdStatus st=radar_parse_decimal(p,b,e,&v); if(st!=MMD_OK) return st; *out=v; span->begin=b; span->end=e; p->pos=e; return MMD_OK; }
static MmdStatus parse_curve_one(MmdChartParser *p,CurveTmp *c,size_t *total_values){ memset(c,0,sizeof(*c)); while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; MmdStatus st=parse_id(p,&c->id,&c->id_span); if(st!=MMD_OK) return st; st=parse_label(p,&c->label,&c->label_span); if(st!=MMD_OK){ free(c->id); free(c->label); c->id=NULL; c->label=NULL; return st; } while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; if(p->pos>=p->len || p->s[p->pos]!='{') return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"missing curve values"); p->pos++; c->value_kind=MMD_RADAR_VALUE_POSITIONAL; int kind_set=0; while(1){ st=radar_skip_brace_spaces(p); if(st!=MMD_OK) return st; if(p->pos>=p->len) return fail(p,MMD_SYNTAX,p->pos,p->pos,"unclosed curve values"); if(p->s[p->pos]=='}'){ c->close_span.begin=p->pos; p->pos++; c->close_span.end=p->pos; break; } if(p->s[p->pos]==',') return fail(p,MMD_SYNTAX,p->pos,p->pos+1,"empty curve value"); int named = p->pos<p->len && is_id_start(p->s[p->pos]); if(!kind_set){ c->value_kind = named ? MMD_RADAR_VALUE_NAMED : MMD_RADAR_VALUE_POSITIONAL; kind_set=1; } else if((named && c->value_kind!=MMD_RADAR_VALUE_NAMED) || (!named && c->value_kind!=MMD_RADAR_VALUE_POSITIONAL)) return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"mixed curve value forms"); if(named){ char *axis_name=NULL; MmdSpan axis_name_span={0,0}; st=parse_id(p,&axis_name,&axis_name_span); if(st!=MMD_OK) return st; if(p->pos<p->len && p->s[p->pos]==':'){ p->pos++; st=radar_skip_brace_spaces(p); if(st!=MMD_OK){ free(axis_name); return st; } } else { if(p->pos>=p->len || !is_sp(p->s[p->pos])){ free(axis_name); return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"missing space before value"); } while(p->pos<p->len && is_sp(p->s[p->pos])) p->pos++; } double v; MmdSpan value_span={0,0}; st=parse_decimal_token(p,&v,&value_span); if(st!=MMD_OK){ free(axis_name); return st; } st=add_curve_value(p,c,total_values,(size_t)-1,v,value_span,axis_name_span,axis_name); if(st!=MMD_OK) return st; } else { double v; MmdSpan value_span={0,0}; MmdSpan empty_span={0,0}; st=parse_decimal_token(p,&v,&value_span); if(st!=MMD_OK) return st; st=add_curve_value(p,c,total_values,(size_t)-1,v,value_span,empty_span,NULL); if(st!=MMD_OK) return st; } st=radar_skip_brace_spaces(p); if(st!=MMD_OK) return st; if(p->pos<p->len && p->s[p->pos]==','){ p->pos++; st=radar_skip_brace_spaces(p); if(st!=MMD_OK) return st; if(p->pos>=p->len) return fail(p,MMD_SYNTAX,p->pos,p->pos,"unclosed curve values"); if(p->s[p->pos]=='}') return fail(p,MMD_SYNTAX,p->pos,p->pos+1,"empty curve value"); continue; } if(p->pos<p->len && p->s[p->pos]=='}'){ c->close_span.begin=p->pos; p->pos++; c->close_span.end=p->pos; break; } return fail(p,MMD_SYNTAX,p->pos,line_end_at(p,p->pos),"unclosed curve values"); } if(c->value_count==0) return fail(p,MMD_SYNTAX,c->close_span.begin,c->close_span.end,"empty curve values"); c->span.begin=c->id_span.begin; c->close_span.end=p->pos; c->span.end=p->pos; return MMD_OK; }
static MmdStatus add_curve(MmdChartParser *p,CurveTmp **curves,size_t *n,size_t *cap,CurveTmp *c){ if(*n>=MMD_MAX_RADAR_CURVES){ free_curve_tmp(c); return fail(p,MMD_LIMIT,c->span.begin,c->span.end,"too many curves"); } if(*n==*cap){ size_t nc=*cap?*cap*2:8; if(nc>MMD_MAX_RADAR_CURVES) nc=MMD_MAX_RADAR_CURVES; CurveTmp *t=(CurveTmp*)realloc(*curves,nc*sizeof(*t)); if(!t){ free_curve_tmp(c); return fail(p,MMD_NO_MEMORY,0,0,"out of memory"); } *curves=t; *cap=nc; } (*curves)[*n]=*c; (*n)++; memset(c,0,sizeof(*c)); return MMD_OK; }
static MmdStatus parse_curve(MmdChartParser *p,CurveTmp **curves,size_t *curve_count,size_t *curve_cap,size_t *total_values){ size_t line_end=line_end_at(p,p->pos); p->pos += 5; while(1){ CurveTmp c; MmdStatus st=parse_curve_one(p,&c,total_values); if(st!=MMD_OK){ free_curve_tmp(&c); return st; } if(curve_exists(*curves,*curve_count,c.id)){ free_curve_tmp(&c); return fail(p,MMD_SYNTAX,c.id_span.begin,c.id_span.end,"duplicate curve id"); } st=add_curve(p,curves,curve_count,curve_cap,&c); if(st!=MMD_OK) return st; line_end=line_end_at(p,p->pos); while(p->pos<line_end && is_sp(p->s[p->pos])) p->pos++; if(p->pos<line_end && p->s[p->pos]==','){ p->pos++; continue; } break; } return radar_finish_line(p,line_end); }
/* RADAR_APPEND4 */
static MmdStatus parse_options(MmdChartParser *p, MmdRadarOptions *o) {
  size_t line_end = line_end_at(p, p->pos);
  while (1) {
    while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
    if (radar_keyword_at(p, p->pos, "showLegend")) { p->pos += 10; while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
      size_t vb = p->pos;
      int v; MmdStatus st = radar_parse_bool(p, &v); if (st != MMD_OK) return st;
      o->show_legend_set = 1; o->show_legend = v; o->show_legend_span.begin = vb; o->show_legend_span.end = p->pos;
    } else if (radar_keyword_at(p, p->pos, "min")) {
      p->pos += 3; while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
      double v; MmdSpan sp = {0,0}; MmdStatus st = parse_decimal_token(p, &v, &sp); if (st != MMD_OK) return st;
      o->min_set = 1; o->min = v; o->min_span = sp;
    } else if (radar_keyword_at(p, p->pos, "max")) {
      p->pos += 3; while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
      double v; MmdSpan sp = {0,0}; MmdStatus st = parse_decimal_token(p, &v, &sp); if (st != MMD_OK) return st;
      o->max_set = 1; o->max = v; o->max_span = sp;
    } else if (radar_keyword_at(p, p->pos, "graticule")) {
      p->pos += 9; while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
      MmdRadarGraticule g; size_t b = p->pos; MmdStatus st = radar_parse_graticule(p, &g); if (st != MMD_OK) return st;
      o->graticule_set = 1; o->graticule = g; o->graticule_span.begin = b; o->graticule_span.end = p->pos;
    } else if (radar_keyword_at(p, p->pos, "ticks")) {
      p->pos += 5; while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
      size_t b = p->pos; size_t e = radar_value_token_end(p, b);
      uint32_t t; MmdStatus st = radar_parse_uint32(p, b, e, &t); if (st != MMD_OK) return st;
      o->ticks_set = 1; o->ticks = t; o->ticks_span.begin = b; o->ticks_span.end = e; p->pos = e;
    } else {
      return fail(p, MMD_SYNTAX, p->pos, line_end, "unknown radar option");
    }
    while (p->pos < line_end && is_sp(p->s[p->pos])) p->pos++;
    if (p->pos < line_end && p->s[p->pos] == ',') { p->pos++; continue; }
    break;
  }
  return radar_finish_line(p, line_end);
}
static int axis_index_for_name(const AxisTmp *axes, size_t n, const char *name, size_t *out) {
  for (size_t i = 0; i < n; i++) if (axes[i].id && strcmp(axes[i].id, name) == 0) { *out = i; return 1; }
  return 0;
}
static MmdStatus resolve_curve_values(MmdChartParser *p, const AxisTmp *axes, size_t axis_count, CurveTmp *c) {
  if (c->value_kind == MMD_RADAR_VALUE_POSITIONAL) {
    if (c->value_count != axis_count) return fail(p, MMD_SYNTAX, c->close_span.begin, c->close_span.end, "curve value count mismatch");
    for (size_t i = 0; i < c->value_count; i++) c->values[i].axis_index = i;
    return MMD_OK;
  }
  if (c->value_count != axis_count) return fail(p, MMD_SYNTAX, c->close_span.begin, c->close_span.end, "curve value count mismatch");
  for (size_t i = 0; i < c->value_count; i++) {
    size_t idx;
    if (!axis_index_for_name(axes, axis_count, c->values[i].axis_name, &idx)) return fail(p, MMD_SYNTAX, c->values[i].axis_name_span.begin, c->values[i].axis_name_span.end, "unknown axis name");
    for (size_t j = 0; j < i; j++) if (c->values[j].axis_index == idx) return fail(p, MMD_SYNTAX, c->values[i].axis_name_span.begin, c->values[i].axis_name_span.end, "duplicate axis name in curve");
    c->values[i].axis_index = idx;
  }
  for (size_t i = 1; i < c->value_count; i++) {
    ValueTmp key = c->values[i];
    size_t j = i;
    while (j > 0 && c->values[j - 1].axis_index > key.axis_index) { c->values[j] = c->values[j - 1]; j--; }
    c->values[j] = key;
  }
  return MMD_OK;
}
static void free_radar_tmp(AxisTmp *axes, size_t axis_count, CurveTmp *curves, size_t curve_count) {
  for (size_t i = 0; i < axis_count; i++) {
    if (axes[i].label != axes[i].id) free(axes[i].label);
    free(axes[i].id);
  }
  free(axes);
  for (size_t i = 0; i < curve_count; i++) free_curve_tmp(&curves[i]);
  free(curves);
}
void mmd_radar_free(MmdRadarDiagram *d) {
  if (!d) return;
  for (size_t i = 0; i < d->axis_count; i++) {
    if (d->axes[i].label != d->axes[i].id) free((void*)d->axes[i].label);
    free((void*)d->axes[i].id);
  }
  free((void*)d->axes);
  for (size_t i = 0; i < d->curve_count; i++) {
    if (d->curves[i].label != d->curves[i].id) free((void*)d->curves[i].label);
    free((void*)d->curves[i].id);
    free((void*)d->curves[i].values);
  }
  free((void*)d->curves);
  mmd_chart_free_meta(&d->meta);
  free(d);
}
MmdStatus mmd_radar_parse(const char *utf8, size_t length, size_t header_pos, MmdRadarDiagram **out, MmdDiagnostic *diag) {
  if (out) *out = NULL;
  MmdChartParser p; mmd_chart_parser_init(&p, utf8, length, diag);
  p.pos = header_pos;
  MmdStatus st = radar_parse_header(&p);
  if (st != MMD_OK) return st;
  MmdRadarDiagram *d = (MmdRadarDiagram*)malloc(sizeof(*d));
  if (!d) return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
  memset(d, 0, sizeof(*d));
  d->options.show_legend_set = 0; d->options.show_legend = 1;
  d->options.min_set = 0; d->options.min = 0.0;
  d->options.max_set = 0; d->options.max = 0.0;
  d->options.graticule_set = 0; d->options.graticule = MMD_RADAR_GRATICULE_CIRCLE;
  d->options.ticks_set = 0; d->options.ticks = 5;
  AxisTmp *axes = NULL; size_t axis_count = 0, axis_cap = 0;
  CurveTmp *curves = NULL; size_t curve_count = 0, curve_cap = 0;
  size_t total_values = 0;
  st = mmd_chart_parse_meta_lines(&p, &d->meta);
  if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
  while (1) {
    st = skip_blank(&p);
    if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
    if (p.pos >= p.len) break;
    size_t before_meta = p.pos;
    st = mmd_chart_parse_meta_lines(&p, &d->meta);
    if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
    if (p.pos != before_meta) continue;
    if (starts_keyword(&p, p.pos, "axis")) {
      st = parse_axis(&p, &axes, &axis_count, &axis_cap);
      if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
    } else if (starts_keyword(&p, p.pos, "curve")) {
      st = parse_curve(&p, &curves, &curve_count, &curve_cap, &total_values);
      if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
    } else if (starts_keyword(&p, p.pos, "showLegend") || starts_keyword(&p, p.pos, "min") || starts_keyword(&p, p.pos, "max") || starts_keyword(&p, p.pos, "graticule") || starts_keyword(&p, p.pos, "ticks")) {
      st = parse_options(&p, &d->options);
      if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
    } else {
      free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d);
      return fail(&p, MMD_SYNTAX, p.pos, line_end_at(&p, p.pos), "unknown radar statement");
    }
  }
  if (axis_count == 0) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_SYNTAX, header_pos, line_end_at(&p, header_pos), "no axes"); }
  if (curve_count == 0) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_SYNTAX, header_pos, line_end_at(&p, header_pos), "no curves"); }
  if (d->options.min_set && d->options.max_set && d->options.min > d->options.max) { MmdSpan cause = (d->options.min_span.begin > d->options.max_span.begin) ? d->options.min_span : d->options.max_span; free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_SYNTAX, cause.begin, cause.end, "min greater than max"); }
  for (size_t i = 0; i < curve_count; i++) {
    st = resolve_curve_values(&p, axes, axis_count, &curves[i]);
    if (st != MMD_OK) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return st; }
  }
  MmdRadarAxis *out_axes = (MmdRadarAxis*)malloc(axis_count * sizeof(MmdRadarAxis));
  if (!out_axes) { free_radar_tmp(axes, axis_count, curves, curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
  for (size_t i = 0; i < axis_count; i++) { out_axes[i].id = axes[i].id; out_axes[i].label = axes[i].label ? axes[i].label : axes[i].id; out_axes[i].span = axes[i].span; out_axes[i].id_span = axes[i].id_span; out_axes[i].label_span = axes[i].label_span; }
  free(axes);
  d->axes = out_axes;
  d->axis_count = axis_count;
  MmdRadarCurve *out_curves = (MmdRadarCurve*)malloc(curve_count * sizeof(MmdRadarCurve));
  if (!out_curves) { for (size_t i=0;i<axis_count;i++){ if (d->axes[i].label != d->axes[i].id) free((void*)d->axes[i].label); free((void*)d->axes[i].id); } free((void*)d->axes); free_radar_tmp(NULL,0,curves,curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
  for (size_t i = 0; i < curve_count; i++) {
    out_curves[i].id = curves[i].id; curves[i].id = NULL;
    out_curves[i].label = curves[i].label ? curves[i].label : out_curves[i].id; curves[i].label = NULL;
    out_curves[i].span = curves[i].span; if (out_curves[i].span.end == 0) { out_curves[i].span.end = curves[i].close_span.end; if (out_curves[i].span.end == 0 && curves[i].value_count > 0) out_curves[i].span.end = curves[i].values[curves[i].value_count - 1].value_span.end + 1; } out_curves[i].id_span = curves[i].id_span; out_curves[i].label_span = curves[i].label_span;
    out_curves[i].value_kind = curves[i].value_kind;
    MmdRadarValue *out_values = (MmdRadarValue*)malloc(curves[i].value_count * sizeof(MmdRadarValue));
    if (!out_values) { for(size_t j=0;j<i;j++){ if (out_curves[j].label != out_curves[j].id) free((void*)out_curves[j].label); free((void*)out_curves[j].id); free((void*)out_curves[j].values); } if (out_curves[i].label != out_curves[i].id) free((void*)out_curves[i].label); free((void*)out_curves[i].id); free(out_curves); for (size_t k=0;k<axis_count;k++){ if (d->axes[k].label != d->axes[k].id) free((void*)d->axes[k].label); free((void*)d->axes[k].id); } free((void*)d->axes); free_radar_tmp(NULL,0,curves,curve_count); mmd_chart_free_meta(&d->meta); free(d); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    for (size_t j = 0; j < curves[i].value_count; j++) { out_values[j].axis_index = curves[i].values[j].axis_index; out_values[j].value = curves[i].values[j].value; out_values[j].value_span = curves[i].values[j].value_span; out_values[j].axis_name_span = curves[i].values[j].axis_name_span; free(curves[i].values[j].axis_name); curves[i].values[j].axis_name = NULL; }
    out_curves[i].values = out_values;
    out_curves[i].value_count = curves[i].value_count;
  }
  for (size_t i = 0; i < curve_count; i++) { free(curves[i].id); free(curves[i].label); for(size_t j=0;j<curves[i].value_count;j++) free(curves[i].values[j].axis_name); free(curves[i].values); }
  free(curves);
  d->curves = out_curves;
  d->curve_count = curve_count;  *out = d;
  return MMD_OK;
}
/* RADAR_APPEND5 */
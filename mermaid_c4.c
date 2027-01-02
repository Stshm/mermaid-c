#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* C4_IMPLEMENTATION_START */
/* C4_TYPES */
typedef struct { char *alias; size_t index; } C4AliasRef;
typedef struct { char *value; MmdSpan span; int set; } C4Arg;
typedef struct {
    MmdChartParser p;
    MmdC4Diagram *d;
    MmdC4Element *elements;
    size_t element_count, element_cap;
    MmdC4Boundary *boundaries;
    size_t boundary_count, boundary_cap;
    MmdC4Relation *relations;
    size_t relation_count, relation_cap;
    MmdC4Update *updates;
    size_t update_count, update_cap;
    C4AliasRef *element_aliases;
    size_t element_alias_count, element_alias_cap;
    C4AliasRef *boundary_aliases;
    size_t boundary_alias_count, boundary_alias_cap;
    size_t boundary_stack[32];
    size_t depth;
    size_t node_stack[32];
    size_t node_depth;
    int block_is_node[32];
    size_t block_depth;
} C4Ctx;

/* C4_HELPERS */
void c4_free_string(char *s) { free(s); }
void c4_free_string_field(const MmdC4StringField *f) { if (f && f->set) free((void *)f->value); }
void c4_free_number_field(const MmdC4NumberField *f) { (void)f; }
void c4_free_uint_field(const MmdC4UintField *f) { (void)f; }

void mmd_c4_free(MmdC4Diagram *c4) {
    if (!c4) return;
    for (size_t i=0; i<c4->element_count; ++i) {
        const MmdC4Element *e = &c4->elements[i];
        free((void *)e->alias);
        c4_free_string_field(&e->label);
        c4_free_string_field(&e->descr);
        c4_free_string_field(&e->techn);
        c4_free_string_field(&e->sprite);
        c4_free_string_field(&e->tags);
        c4_free_string_field(&e->link);
    }
    for (size_t i=0; i<c4->boundary_count; ++i) {
        const MmdC4Boundary *b = &c4->boundaries[i];
        free((void *)b->alias);
        c4_free_string_field(&b->label);
        c4_free_string_field(&b->type);
        c4_free_string_field(&b->tags);
        c4_free_string_field(&b->link);
    }
    for (size_t i=0; i<c4->relation_count; ++i) {
        const MmdC4Relation *r = &c4->relations[i];
        free((void *)r->from_alias);
        free((void *)r->to_alias);
        c4_free_string_field(&r->label);
        c4_free_string_field(&r->techn);
        c4_free_string_field(&r->descr);
        c4_free_string_field(&r->sprite);
        c4_free_string_field(&r->tags);
        c4_free_string_field(&r->link);
    }
    for (size_t i=0; i<c4->update_count; ++i) {
        const MmdC4Update *u = &c4->updates[i];
        free((void *)u->target_alias);
        free((void *)u->from_alias);
        free((void *)u->to_alias);
        c4_free_string_field(&u->bg_color);
        c4_free_string_field(&u->font_color);
        c4_free_string_field(&u->border_color);
        c4_free_string_field(&u->shadowing);
        c4_free_string_field(&u->shape);
        c4_free_string_field(&u->sprite);
        c4_free_string_field(&u->techn);
        c4_free_string_field(&u->legend_text);
        c4_free_string_field(&u->legend_sprite);
        c4_free_string_field(&u->text_color);
        c4_free_string_field(&u->line_color);
    }
    free((void *)c4->elements);
    free((void *)c4->boundaries);
    free((void *)c4->relations);
    free((void *)c4->updates);
    mmd_chart_free_meta(&c4->meta);
    free(c4);
}

/* C4_PARSE_HELPERS */
static int c4_is_id_start(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
static int c4_is_id_char(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-';}
static int c4_is_sp(char c){return c==' '||c==9;}
static MmdStatus c4_fail(MmdChartParser *p,MmdStatus st,size_t b,size_t e,const char*m){return mmd_chart_fail(p,st,b,e,m);}
static size_t c4_line_end(const MmdChartParser *p,size_t at){return mmd_chart_line_end_at(p,at);}
static int c4_starts(const MmdChartParser *p,size_t at,const char*lit){size_t n=strlen(lit);if(at+n>p->len)return 0;return memcmp(p->s+at,lit,n)==0;}
static MmdStatus c4_parse_quoted(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;if(b>=p->len)return c4_fail(p,MMD_SYNTAX,b,b,"missing value");char q=p->s[b];if(q!=34&&q!=39)return c4_fail(p,MMD_SYNTAX,b,b,"invalid value");size_t i=b+1,dec=0;while(i<p->len){char c=p->s[i];if(c==10||c==13)break;if(c==92&&i+1<p->len){char d=p->s[i+1];if(d==q||d==92){dec++;i+=2;continue;}dec+=2;i+=2;continue;}if(c==q){size_t e=i+1;if(dec>MMD_MAX_LABEL_BYTES)return c4_fail(p,MMD_LIMIT,b,e,"value too long");char*o=(char*)malloc(dec+1);if(!o)return c4_fail(p,MMD_NO_MEMORY,0,0,"out of memory");size_t j=0;for(size_t k=b+1;k<i;k++){char x=p->s[k];if(x==92&&k+1<i){char y=p->s[k+1];if(y==q||y==92){o[j++]=y;k++;continue;}}o[j++]=x;}o[j]=0;*out=o;span->begin=b;span->end=e;p->pos=e;return MMD_OK;}dec++;i++;}return c4_fail(p,MMD_SYNTAX,b,c4_line_end(p,b),"unclosed value");}
static MmdStatus c4_parse_bare(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;while(p->pos<p->len){char c=p->s[p->pos];if(c=='(')return c4_fail(p,MMD_UNSUPPORTED,b,p->pos+1,"nested value");if(c==','||c==')'||c==10||c==13||c4_is_sp(c)||c=='{'||c=='}'||(c=='%'&&p->pos+1<p->len&&p->s[p->pos+1]=='%'))break;p->pos++;}size_t e=p->pos;if(e==b)return c4_fail(p,MMD_SYNTAX,b,b,"missing value");if(e-b>MMD_MAX_LABEL_BYTES)return c4_fail(p,MMD_LIMIT,b,e,"value too long");char*o=(char*)malloc(e-b+1);if(!o)return c4_fail(p,MMD_NO_MEMORY,0,0,"out of memory");memcpy(o,p->s+b,e-b);o[e-b]=0;*out=o;span->begin=b;span->end=e;return MMD_OK;}static size_t c4_find_alias(const C4AliasRef *refs,size_t count,const char*alias){if(!alias)return SIZE_MAX;for(size_t i=0;i<count;i++)if(refs[i].alias&&strcmp(refs[i].alias,alias)==0)return refs[i].index;return SIZE_MAX;}
static MmdStatus c4_add_alias(C4Ctx *ctx,C4AliasRef **refs,size_t *count,size_t *cap,const char*alias,MmdSpan alias_span,size_t index){for(size_t i=0;i<*count;i++)if((*refs)[i].alias&&strcmp((*refs)[i].alias,alias)==0)return c4_fail(&ctx->p,MMD_SYNTAX,alias_span.begin,alias_span.end,"duplicate alias");if(*count==*cap){size_t nc=*cap?*cap*2:8;C4AliasRef*nr=(C4AliasRef*)realloc(*refs,nc*sizeof(*nr));if(!nr)return c4_fail(&ctx->p,MMD_NO_MEMORY,0,0,"out of memory");*refs=nr;*cap=nc;}(*refs)[*count].alias=strdup(alias);if(!(*refs)[*count].alias)return c4_fail(&ctx->p,MMD_NO_MEMORY,0,0,"out of memory");(*refs)[*count].index=index;(*count)++;return MMD_OK;}
static void c4_free_aliases(C4AliasRef *refs,size_t count){for(size_t i=0;i<count;i++)free(refs[i].alias);free(refs);}
static MmdStatus c4_finish_call(MmdChartParser *p,size_t line_end){while(p->pos<line_end&&c4_is_sp(p->s[p->pos]))p->pos++;if(p->pos+1<line_end&&p->s[p->pos]==37&&p->s[p->pos+1]==37){if(p->pos+2<line_end&&p->s[p->pos+2]==123)return c4_fail(p,MMD_UNSUPPORTED,p->pos,line_end,"directive");p->pos=line_end;}while(p->pos<line_end&&c4_is_sp(p->s[p->pos]))p->pos++;if(p->pos<line_end)return c4_fail(p,MMD_SYNTAX,p->pos,line_end,"extra text");p->pos=line_end;return MMD_OK;}
/* C4_ARG_HELPERS */
typedef struct { char *key; char *value; MmdSpan span; int set; } C4ArgEx;
static void c4_clear_args_ex(C4ArgEx *args,size_t n){for(size_t i=0;i<n;i++){free(args[i].key);free(args[i].value);}}
static MmdStatus c4_parse_key(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;if(b>=p->len||!c4_is_id_start(p->s[b]))return c4_fail(p,MMD_SYNTAX,b,b,"invalid key");size_t e=b+1;while(e<p->len&&c4_is_id_char(p->s[e]))e++;if(e-b>MMD_MAX_ID_BYTES)return c4_fail(p,MMD_LIMIT,b,e,"key too long");char*o=(char*)malloc(e-b+1);if(!o)return c4_fail(p,MMD_NO_MEMORY,0,0,"out of memory");memcpy(o,p->s+b,e-b);o[e-b]=0;*out=o;span->begin=b;span->end=e;p->pos=e;return MMD_OK;}
static MmdStatus c4_parse_call_args(C4Ctx *ctx,C4ArgEx *args,size_t *count){MmdChartParser *p=&ctx->p;if(p->pos>=p->len||p->s[p->pos]!=40)return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"missing (");p->pos++;*count=0;int after_comma=0;while(1){while(p->pos<p->len&&(c4_is_sp(p->s[p->pos])||p->s[p->pos]==10||p->s[p->pos]==13))p->pos++;if(p->pos>=p->len)return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"unclosed (");if(p->s[p->pos]==41){if(after_comma)return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"trailing comma");p->pos++;break;}if(p->s[p->pos]==44){if(*count>=MMD_MAX_C4_ARGS)return c4_fail(p,MMD_LIMIT,p->pos,p->pos,"too many arguments");args[*count].key=NULL;args[*count].value=NULL;args[*count].span.begin=p->pos;args[*count].span.end=p->pos;args[*count].set=0;(*count)++;p->pos++;after_comma=1;continue;}if(*count>=MMD_MAX_C4_ARGS)return c4_fail(p,MMD_LIMIT,p->pos,p->pos,"too many arguments");args[*count].key=NULL;args[*count].value=NULL;args[*count].set=0;args[*count].span.begin=p->pos;args[*count].span.end=p->pos;if(p->s[p->pos]==36){p->pos++;char*key=NULL;MmdSpan ksp;MmdStatus st=c4_parse_key(p,&key,&ksp);if(st!=MMD_OK)return st;args[*count].key=key;while(p->pos<p->len&&c4_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len||p->s[p->pos]!=61){free(key);args[*count].key=NULL;return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"missing =");}p->pos++;while(p->pos<p->len&&c4_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len){free(args[*count].key);args[*count].key=NULL;return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"missing value");}MmdStatus st2;if(p->s[p->pos]==34||p->s[p->pos]==39)st2=c4_parse_quoted(p,&args[*count].value,&args[*count].span);else st2=c4_parse_bare(p,&args[*count].value,&args[*count].span);if(st2!=MMD_OK){free(args[*count].key);args[*count].key=NULL;return st2;}args[*count].set=1;}else{if(p->s[p->pos]==44||p->s[p->pos]==41){args[*count].set=0;}else{MmdStatus st2;if(p->s[p->pos]==34||p->s[p->pos]==39)st2=c4_parse_quoted(p,&args[*count].value,&args[*count].span);else st2=c4_parse_bare(p,&args[*count].value,&args[*count].span);if(st2!=MMD_OK){free(args[*count].key);args[*count].key=NULL;return st2;}args[*count].set=1;}}(*count)++;while(p->pos<p->len&&c4_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len)return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"unclosed (");if(p->s[p->pos]==44){p->pos++;after_comma=1;continue;}if(p->s[p->pos]==41){p->pos++;break;}if(p->s[p->pos]==10||p->s[p->pos]==13){size_t save=p->pos;while(save<p->len&&(c4_is_sp(p->s[save])||p->s[save]==10||p->s[save]==13))save++;if(save<p->len&&p->s[save]==41){p->pos=save;p->pos++;break;}return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"newline not allowed here");}return c4_fail(p,MMD_SYNTAX,p->pos,p->pos,"unexpected token in arguments");}return MMD_OK;}static MmdStatus c4_set_string_field(MmdChartParser *p,MmdC4StringField *f,const char*value,MmdSpan span){if(f->set){free((void*)value);return c4_fail(p,MMD_SYNTAX,span.begin,span.end,"duplicate field");}f->value=value;f->span=span;f->set=1;return MMD_OK;}
/* C4_PARSE_BODY */
/* C4_PARSE_BODY_PART1 */
static int c4_is_element_kw(const char*lit){return strcmp(lit,"Person")==0||strcmp(lit,"Person_Ext")==0||strcmp(lit,"System")==0||strcmp(lit,"SystemDb")==0||strcmp(lit,"SystemQueue")==0||strcmp(lit,"System_Ext")==0||strcmp(lit,"SystemDb_Ext")==0||strcmp(lit,"SystemQueue_Ext")==0||strcmp(lit,"Container")==0||strcmp(lit,"ContainerDb")==0||strcmp(lit,"ContainerQueue")==0||strcmp(lit,"Container_Ext")==0||strcmp(lit,"ContainerDb_Ext")==0||strcmp(lit,"ContainerQueue_Ext")==0||strcmp(lit,"Component")==0||strcmp(lit,"ComponentDb")==0||strcmp(lit,"ComponentQueue")==0||strcmp(lit,"Component_Ext")==0||strcmp(lit,"ComponentDb_Ext")==0||strcmp(lit,"ComponentQueue_Ext")==0;}
static int c4_is_boundary_kw(const char*lit){return strcmp(lit,"Boundary")==0||strcmp(lit,"Enterprise_Boundary")==0||strcmp(lit,"System_Boundary")==0||strcmp(lit,"Container_Boundary")==0;}
static int c4_is_node_kw(const char*lit){return strcmp(lit,"Deployment_Node")==0||strcmp(lit,"Node")==0||strcmp(lit,"Node_L")==0||strcmp(lit,"Node_R")==0;}
static int c4_is_rel_kw(const char*lit){return strcmp(lit,"Rel")==0||strcmp(lit,"BiRel")==0||strcmp(lit,"Rel_Back")==0||strcmp(lit,"Rel_U")==0||strcmp(lit,"Rel_D")==0||strcmp(lit,"Rel_L")==0||strcmp(lit,"Rel_R")==0||strcmp(lit,"Rel_Up")==0||strcmp(lit,"Rel_Down")==0||strcmp(lit,"Rel_Left")==0||strcmp(lit,"Rel_Right")==0;}
static MmdC4ElementKind c4_elem_kind(const char*lit,int*ext){*ext=0;if(strstr(lit,"_Ext")){*ext=1;}if(strcmp(lit,"Person")==0||strcmp(lit,"Person_Ext")==0)return MMD_C4_ELEMENT_PERSON;if(strcmp(lit,"System")==0||strcmp(lit,"System_Ext")==0)return MMD_C4_ELEMENT_SYSTEM;if(strcmp(lit,"SystemDb")==0||strcmp(lit,"SystemDb_Ext")==0)return MMD_C4_ELEMENT_SYSTEM_DB;if(strcmp(lit,"SystemQueue")==0||strcmp(lit,"SystemQueue_Ext")==0)return MMD_C4_ELEMENT_SYSTEM_QUEUE;if(strcmp(lit,"Container")==0||strcmp(lit,"Container_Ext")==0)return MMD_C4_ELEMENT_CONTAINER;if(strcmp(lit,"ContainerDb")==0||strcmp(lit,"ContainerDb_Ext")==0)return MMD_C4_ELEMENT_CONTAINER_DB;if(strcmp(lit,"ContainerQueue")==0||strcmp(lit,"ContainerQueue_Ext")==0)return MMD_C4_ELEMENT_CONTAINER_QUEUE;if(strcmp(lit,"Component")==0||strcmp(lit,"Component_Ext")==0)return MMD_C4_ELEMENT_COMPONENT;if(strcmp(lit,"ComponentDb")==0||strcmp(lit,"ComponentDb_Ext")==0)return MMD_C4_ELEMENT_COMPONENT_DB;if(strcmp(lit,"ComponentQueue")==0||strcmp(lit,"ComponentQueue_Ext")==0)return MMD_C4_ELEMENT_COMPONENT_QUEUE;return MMD_C4_ELEMENT_NODE;}
static MmdC4BoundaryKind c4_bnd_kind(const char*lit){if(strcmp(lit,"Enterprise_Boundary")==0)return MMD_C4_BOUNDARY_ENTERPRISE;if(strcmp(lit,"System_Boundary")==0)return MMD_C4_BOUNDARY_SYSTEM;if(strcmp(lit,"Container_Boundary")==0)return MMD_C4_BOUNDARY_CONTAINER;return MMD_C4_BOUNDARY_GENERIC;}
static MmdC4RelationKind c4_rel_kind(const char*lit){if(strcmp(lit,"BiRel")==0)return MMD_C4_RELATION_BI_REL;if(strcmp(lit,"Rel_Back")==0)return MMD_C4_RELATION_REL_BACK;if(strcmp(lit,"RelIndex")==0)return MMD_C4_RELATION_REL_INDEX;return MMD_C4_RELATION_REL;}
static MmdC4DirectionHint c4_dir_hint(const char*lit){if(strcmp(lit,"Rel_U")==0||strcmp(lit,"Rel_Up")==0)return MMD_C4_DIRECTION_UP;if(strcmp(lit,"Rel_D")==0||strcmp(lit,"Rel_Down")==0)return MMD_C4_DIRECTION_DOWN;if(strcmp(lit,"Rel_L")==0||strcmp(lit,"Rel_Left")==0)return MMD_C4_DIRECTION_LEFT;if(strcmp(lit,"Rel_R")==0||strcmp(lit,"Rel_Right")==0)return MMD_C4_DIRECTION_RIGHT;return MMD_C4_DIRECTION_NONE;}
static MmdC4PlacementHint c4_place_hint(const char*lit){if(strcmp(lit,"Node_L")==0)return MMD_C4_PLACEMENT_LEFT;if(strcmp(lit,"Node_R")==0)return MMD_C4_PLACEMENT_RIGHT;return MMD_C4_PLACEMENT_NONE;}
/* C4_PARSE_BODY_PART2 */
static int c4_is_digit(char c){return c>='0'&&c<='9';}
static MmdStatus c4_parse_uint_arg(MmdChartParser *p,const C4ArgEx *a,uint32_t min,uint32_t max,uint32_t *out){if(!a->set)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"missing value");const char*s=a->value;if(!s||!c4_is_digit(s[0]))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid integer");unsigned long long v=0;for(const char*q=s;*q;q++){if(!c4_is_digit(*q))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid integer");unsigned d=(unsigned)(*q-'0');if(v>(0xFFFFFFFFULL-d)/10)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"integer too large");v=v*10+d;if(v>max)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"integer too large");}if(v<min)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"integer out of range");*out=(uint32_t)v;return MMD_OK;}
static MmdStatus c4_parse_double_arg(MmdChartParser *p,const C4ArgEx *a,double *out){if(!a->set)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"missing value");const char*s=a->value;if(!s)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid number");const char*q=s;int neg=0;if(*q=='+'||*q=='-'){neg=*q=='-';q++;}if(!c4_is_digit(*q)&&!(*q=='.'&&c4_is_digit(q[1])))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid number");double val=0;while(c4_is_digit(*q)){if(val>1.7976931348623157e307)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"number out of range");val=val*10.0+(double)(*q-'0');if(val>1.7976931348623157e308)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"number out of range");q++;}if(*q=='.'){q++;if(!c4_is_digit(*q))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid number");double frac=0.1;while(c4_is_digit(*q)){val+=(double)(*q-'0')*frac;frac*=0.1;q++;}}if(*q!=0)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid number");if(val>1.7976931348623157e308)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"number out of range");*out=neg?-val:val;return MMD_OK;}
static int c4_find_key(const char *const *keys,size_t n,const char *key){for(size_t i=0;i<n;i++)if(strcmp(keys[i],key)==0)return (int)i;return -1;}
static void c4_free_fields(MmdC4StringField *f,size_t n){for(size_t i=0;i<n;i++)c4_free_string_field(&f[i]);}
static MmdStatus c4_validate_call_args(C4Ctx *ctx,C4ArgEx *args,size_t count,size_t required,size_t optional,size_t *pos_count){MmdChartParser *p=&ctx->p;size_t pc=0;int seen_named=0;for(size_t i=0;i<count;i++){if(args[i].key){if(!args[i].set)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"missing value");seen_named=1;}else{if(seen_named)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"positional after named");pc++;}}if(pc<required)return c4_fail(p,MMD_SYNTAX,0,0,"missing required argument");if(pc>required+optional)return c4_fail(p,MMD_SYNTAX,0,0,"too many positional arguments");for(size_t i=0;i<required;i++){if(args[i].key||!args[i].set)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"required argument missing");}*pos_count=pc;return MMD_OK;}
static MmdStatus c4_apply_optional_strings(C4Ctx *ctx,C4ArgEx *args,size_t count,size_t pos_count,size_t required,const char *const *keys,size_t opt,MmdC4StringField *fields){MmdChartParser *p=&ctx->p;for(size_t i=required;i<pos_count;i++){size_t idx=i-required;if(idx>=opt)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"too many positional arguments");if(args[i].set){if(c4_set_string_field(p,&fields[idx],args[i].value,args[i].span)!=MMD_OK)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"duplicate field");args[i].value=NULL;}}for(size_t i=0;i<count;i++){if(!args[i].key)continue;int idx=c4_find_key(keys,opt,args[i].key);if(idx<0)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"unknown argument");if(c4_set_string_field(p,&fields[idx],args[i].value,args[i].span)!=MMD_OK)return c4_fail(p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"duplicate field");args[i].value=NULL;}return MMD_OK;}
static MmdStatus c4_take_alias(C4Ctx *ctx,C4ArgEx *a,char **out,MmdSpan *span){MmdChartParser *p=&ctx->p;if(!a->set)return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"missing alias");const char*v=a->value;size_t n=strlen(v);if(n==0||!c4_is_id_start(v[0]))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid alias");for(size_t i=1;i<n;i++)if(!c4_is_id_char(v[i]))return c4_fail(p,MMD_SYNTAX,a->span.begin,a->span.end,"invalid alias");if(n>MMD_MAX_ID_BYTES)return c4_fail(p,MMD_LIMIT,a->span.begin,a->span.end,"alias too long");*out=a->value;a->value=NULL;*span=a->span;return MMD_OK;}
/* C4_PARSE_BODY_PART3 */
static void c4_free_ctx(C4Ctx *ctx) {
    if (!ctx) return;
    for (size_t i = 0; i < ctx->element_count; i++) {
        MmdC4Element *e = &ctx->elements[i];
        free((void *)e->alias);
        c4_free_string_field(&e->label);
        c4_free_string_field(&e->descr);
        c4_free_string_field(&e->techn);
        c4_free_string_field(&e->sprite);
        c4_free_string_field(&e->tags);
        c4_free_string_field(&e->link);
    }
    free(ctx->elements);
    for (size_t i = 0; i < ctx->boundary_count; i++) {
        MmdC4Boundary *b = &ctx->boundaries[i];
        free((void *)b->alias);
        c4_free_string_field(&b->label);
        c4_free_string_field(&b->type);
        c4_free_string_field(&b->tags);
        c4_free_string_field(&b->link);
    }
    free(ctx->boundaries);
    for (size_t i = 0; i < ctx->relation_count; i++) {
        MmdC4Relation *r = &ctx->relations[i];
        free((void *)r->from_alias);
        free((void *)r->to_alias);
        c4_free_string_field(&r->label);
        c4_free_string_field(&r->techn);
        c4_free_string_field(&r->descr);
        c4_free_string_field(&r->sprite);
        c4_free_string_field(&r->tags);
        c4_free_string_field(&r->link);
    }
    free(ctx->relations);
    for (size_t i = 0; i < ctx->update_count; i++) {
        MmdC4Update *u = &ctx->updates[i];
        free((void *)u->target_alias);
        free((void *)u->from_alias);
        free((void *)u->to_alias);
        c4_free_string_field(&u->bg_color);
        c4_free_string_field(&u->font_color);
        c4_free_string_field(&u->border_color);
        c4_free_string_field(&u->shadowing);
        c4_free_string_field(&u->shape);
        c4_free_string_field(&u->sprite);
        c4_free_string_field(&u->techn);
        c4_free_string_field(&u->legend_text);
        c4_free_string_field(&u->legend_sprite);
        c4_free_string_field(&u->text_color);
        c4_free_string_field(&u->line_color);
    }
    free(ctx->updates);
    c4_free_aliases(ctx->element_aliases, ctx->element_alias_count);
    c4_free_aliases(ctx->boundary_aliases, ctx->boundary_alias_count);
    ctx->elements = NULL; ctx->element_count = 0; ctx->element_cap = 0;
    ctx->boundaries = NULL; ctx->boundary_count = 0; ctx->boundary_cap = 0;
    ctx->relations = NULL; ctx->relation_count = 0; ctx->relation_cap = 0;
    ctx->updates = NULL; ctx->update_count = 0; ctx->update_cap = 0;
    ctx->element_aliases = NULL; ctx->element_alias_count = 0; ctx->element_alias_cap = 0;
    ctx->boundary_aliases = NULL; ctx->boundary_alias_count = 0; ctx->boundary_alias_cap = 0;
}
/* C4_PARSE_BODY_PART4 */
static const char *const c4_keys_person[] = {"descr","sprite","tags","link"};
static const char *const c4_keys_container[] = {"techn","descr","sprite","tags","link"};
static const char *const c4_keys_node[] = {"type","descr","sprite","tags","link"};
static MmdStatus c4_ensure_array(C4Ctx *ctx, void **arr, size_t *count, size_t *cap, size_t item_size, size_t max) {
    if (*count >= max) return c4_fail(&ctx->p, MMD_LIMIT, ctx->p.pos, ctx->p.pos, "too many items");
    if (*count == *cap) {
        size_t nc = *cap ? *cap * 2 : 8;
        if (nc > max) nc = max;
        void *na = realloc(*arr, nc * item_size);
        if (!na) return c4_fail(&ctx->p, MMD_NO_MEMORY, 0, 0, "out of memory");
        *arr = na;
        *cap = nc;
    }
    return MMD_OK;
}
static MmdStatus c4_validate_optional_strings(C4Ctx *ctx, C4ArgEx *args, size_t count, size_t pos_count, size_t required, const char *const *keys, size_t opt) {
    unsigned int used = 0;
    for (size_t i = required; i < pos_count; i++) {
        if (!args[i].set) continue;
        size_t idx = i - required;
        if (idx >= opt) return c4_fail(&ctx->p, MMD_SYNTAX, args[i].span.begin, args[i].span.end, "too many positional arguments");
        if (used & (1u << (unsigned)idx)) return c4_fail(&ctx->p, MMD_SYNTAX, args[i].span.begin, args[i].span.end, "duplicate field");
        used |= (1u << (unsigned)idx);
    }
    for (size_t i = 0; i < count; i++) {
        if (!args[i].key) continue;
        int idx = c4_find_key(keys, opt, args[i].key);
        if (idx < 0) return c4_fail(&ctx->p, MMD_SYNTAX, args[i].span.begin, args[i].span.end, "unknown argument");
        if (used & (1u << (unsigned)idx)) return c4_fail(&ctx->p, MMD_SYNTAX, args[i].span.begin, args[i].span.end, "duplicate field");
        used |= (1u << (unsigned)idx);
    }
    return MMD_OK;
}
static MmdStatus c4_set_field_safe(C4Ctx *ctx, MmdC4StringField *f, C4ArgEx *a) {
    char *v = a->value;
    a->value = NULL;
    return c4_set_string_field(&ctx->p, f, v, a->span);
}
static MmdStatus c4_skip_blanks(C4Ctx *ctx);
static MmdStatus c4_parse_element(C4Ctx *ctx, const char *lit, size_t call_begin) {
    C4ArgEx args[MMD_MAX_C4_ARGS];
    size_t count = 0, pos_count = 0, opt = 0;
    const char *const *keys = NULL;
    int ext = 0;
    MmdC4ElementKind kind = c4_elem_kind(lit, &ext);
    MmdStatus st = c4_parse_call_args(ctx, args, &count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    if (c4_is_node_kw(lit)) { opt = 5; keys = c4_keys_node; }
    else if (kind == MMD_C4_ELEMENT_PERSON || kind == MMD_C4_ELEMENT_SYSTEM || kind == MMD_C4_ELEMENT_SYSTEM_DB || kind == MMD_C4_ELEMENT_SYSTEM_QUEUE) { opt = 4; keys = c4_keys_person; }
    else { opt = 5; keys = c4_keys_container; }
    st = c4_validate_call_args(ctx, args, count, 2, opt, &pos_count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_validate_optional_strings(ctx, args, count, pos_count, 2, keys, opt);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    char *alias = NULL;
    MmdSpan alias_span;
    st = c4_take_alias(ctx, &args[0], &alias, &alias_span);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    MmdC4StringField label;
    memset(&label, 0, sizeof(label));
    st = c4_set_field_safe(ctx, &label, &args[1]);
    if (st != MMD_OK) { free(alias); c4_clear_args_ex(args, count); return st; }
    MmdC4StringField fields[5];
    memset(fields, 0, sizeof(fields));
    st = c4_apply_optional_strings(ctx, args, count, pos_count, 2, keys, opt, fields);
    if (st != MMD_OK) { free(alias); c4_free_string_field(&label); c4_free_fields(fields, opt); c4_clear_args_ex(args, count); return st; }
    st = c4_ensure_array(ctx, (void **)&ctx->elements, &ctx->element_count, &ctx->element_cap, sizeof(MmdC4Element), MMD_MAX_C4_ELEMENTS);
    if (st != MMD_OK) { free(alias); c4_free_string_field(&label); c4_free_fields(fields, opt); c4_clear_args_ex(args, count); return st; }
    st = c4_add_alias(ctx, &ctx->element_aliases, &ctx->element_alias_count, &ctx->element_alias_cap, alias, alias_span, ctx->element_count);
    if (st != MMD_OK) { free(alias); c4_free_string_field(&label); c4_free_fields(fields, opt); c4_clear_args_ex(args, count); return st; }
    MmdC4Element *e = &ctx->elements[ctx->element_count];
    memset(e, 0, sizeof(*e));
    e->kind = kind;
    e->external = ext;
    e->placement_hint = c4_place_hint(lit);
    e->alias = alias;
    e->alias_span = alias_span;
    e->label = label;
    if (c4_is_node_kw(lit)) { e->techn = fields[0]; e->descr = fields[1]; e->sprite = fields[2]; e->tags = fields[3]; e->link = fields[4]; }
    else if (kind == MMD_C4_ELEMENT_PERSON || kind == MMD_C4_ELEMENT_SYSTEM || kind == MMD_C4_ELEMENT_SYSTEM_DB || kind == MMD_C4_ELEMENT_SYSTEM_QUEUE) { e->descr = fields[0]; e->sprite = fields[1]; e->tags = fields[2]; e->link = fields[3]; }
    else { e->techn = fields[0]; e->descr = fields[1]; e->sprite = fields[2]; e->tags = fields[3]; e->link = fields[4]; }
    e->parent_boundary = ctx->depth ? ctx->boundary_stack[ctx->depth - 1] : SIZE_MAX;
    e->parent_node = ctx->node_depth ? ctx->node_stack[ctx->node_depth - 1] : SIZE_MAX;
    e->span.begin = call_begin;
    e->span.end = ctx->p.pos;
    ctx->element_count++;
    if (c4_is_node_kw(lit)) {
        int opened = 0;
        size_t saved = ctx->p.pos;
        size_t le = c4_line_end(&ctx->p, saved);
        size_t scan = saved;
        while (scan < le && c4_is_sp(ctx->p.s[scan])) scan++;
        if (scan < le && ctx->p.s[scan] == 123) {
            ctx->p.pos = scan + 1;
            opened = 1;
        } else if (scan < le && ctx->p.s[scan] == 37 && scan + 1 < le && ctx->p.s[scan + 1] == 37) {
            if (scan + 2 < le && ctx->p.s[scan + 2] == 123) { c4_clear_args_ex(args, count); return c4_fail(&ctx->p, MMD_UNSUPPORTED, scan, le, "directive"); }
            ctx->p.pos = scan;
            mmd_chart_skip_line(&ctx->p);
            st = c4_skip_blanks(ctx);
            if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
            if (ctx->p.pos < ctx->p.len && ctx->p.s[ctx->p.pos] == 123) {
                ctx->p.pos++;
                opened = 1;
            } else {
                ctx->p.pos = saved;
                st = c4_finish_call(&ctx->p, le);
                if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
            }
        } else if (scan >= le) {
            ctx->p.pos = saved;
            st = c4_skip_blanks(ctx);
            if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
            if (ctx->p.pos < ctx->p.len && ctx->p.s[ctx->p.pos] == 123) {
                ctx->p.pos++;
                opened = 1;
            } else {
                ctx->p.pos = saved;
                st = c4_finish_call(&ctx->p, le);
                if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
            }
        } else {
            st = c4_finish_call(&ctx->p, le);
            if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
        }
        if (opened) {
            if (ctx->block_depth >= MMD_MAX_C4_NESTING_DEPTH) { c4_clear_args_ex(args, count); return c4_fail(&ctx->p, MMD_LIMIT, ctx->p.pos, ctx->p.pos, "nesting too deep"); }
            ctx->block_is_node[ctx->block_depth++] = 1;
            ctx->node_stack[ctx->node_depth++] = ctx->element_count - 1;
        }
    } else {
        st = c4_finish_call(&ctx->p, c4_line_end(&ctx->p, ctx->p.pos));
        if (st != MMD_OK) { c4_clear_args_ex(args, count); return st; }
    }
    c4_clear_args_ex(args, count);
    return MMD_OK;
}
/* C4_PARSE_BODY_PART5 */
static MmdStatus c4_parse_boundary(C4Ctx *ctx, const char *lit, size_t call_start) {
    static const char *const keys_type[] = {"type", "tags", "link"};
    static const char *const keys_tags[] = {"tags", "link"};
    C4ArgEx args[MMD_MAX_C4_ARGS];
    size_t count = 0, pos_count = 0;
    MmdStatus st;
    MmdC4Boundary b;
    memset(&b, 0, sizeof(b));
    b.parent_boundary = ctx->depth ? ctx->boundary_stack[ctx->depth - 1] : SIZE_MAX;
    st = c4_parse_call_args(ctx, args, &count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_validate_call_args(ctx, args, count, 2, 3, &pos_count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_ensure_array(ctx, (void **)&ctx->boundaries, &ctx->boundary_count, &ctx->boundary_cap, sizeof(MmdC4Boundary), MMD_MAX_C4_BOUNDARIES);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    ctx->boundaries[ctx->boundary_count] = b;
    ctx->boundary_count++;
    MmdC4Boundary *bd = &ctx->boundaries[ctx->boundary_count - 1];
    st = c4_take_alias(ctx, &args[0], (char**)&bd->alias, &bd->alias_span);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    bd->label.value = args[1].value;
    bd->label.span = args[1].span;
    bd->label.set = 1;
    args[1].value = NULL;
    int has_type = strcmp(lit, "Boundary") == 0;
    const char *const *keys = has_type ? keys_type : keys_tags;
    size_t opt = has_type ? 3 : 2;
    MmdC4StringField *fields = has_type ? &bd->type : &bd->tags;
    st = c4_validate_optional_strings(ctx, args, count, pos_count, 2, keys, opt);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_apply_optional_strings(ctx, args, count, pos_count, 2, keys, opt, fields);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    bd->kind = c4_bnd_kind(lit);
    bd->span.begin = call_start;
    bd->span.end = ctx->p.pos;
    st = c4_add_alias(ctx, &ctx->boundary_aliases, &ctx->boundary_alias_count, &ctx->boundary_alias_cap, bd->alias, bd->alias_span, ctx->boundary_count - 1);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    c4_clear_args_ex(args, count);
    return MMD_OK;
}
static MmdStatus c4_parse_relation(C4Ctx *ctx, const char *lit, size_t call_start) {
    static const char *const keys_rel[] = {"techn", "descr", "sprite", "tags", "link"};
    static const char *const keys_index[] = {"tags", "link"};
    C4ArgEx args[MMD_MAX_C4_ARGS];
    size_t count = 0, pos_count = 0;
    MmdStatus st;
    MmdC4Relation r;
    memset(&r, 0, sizeof(r));
    r.from_index = SIZE_MAX;
    r.to_index = SIZE_MAX;
    int is_index = strcmp(lit, "RelIndex") == 0;
    size_t required = is_index ? 4 : 3;
    size_t opt = is_index ? 2 : 5;
    const char *const *keys = is_index ? keys_index : keys_rel;
    st = c4_parse_call_args(ctx, args, &count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_validate_call_args(ctx, args, count, required, opt, &pos_count);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_ensure_array(ctx, (void **)&ctx->relations, &ctx->relation_count, &ctx->relation_cap, sizeof(MmdC4Relation), MMD_MAX_C4_RELATIONS);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    ctx->relations[ctx->relation_count] = r;
    ctx->relation_count++;
    MmdC4Relation *rel = &ctx->relations[ctx->relation_count - 1];
    size_t from_i = is_index ? 1 : 0;
    size_t to_i = is_index ? 2 : 1;
    size_t label_i = is_index ? 3 : 2;
    st = c4_take_alias(ctx, &args[from_i], (char**)&rel->from_alias, &rel->from_span);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    st = c4_take_alias(ctx, &args[to_i], (char**)&rel->to_alias, &rel->to_span);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    rel->label.value = args[label_i].value;
    rel->label.span = args[label_i].span;
    rel->label.set = 1;
    args[label_i].value = NULL;
    if (is_index) {
        uint32_t idx = 0;
        st = c4_parse_uint_arg(&ctx->p, &args[0], 0, 0xFFFFFFFFu, &idx);
        if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
        rel->index.value = idx;
        rel->index.span = args[0].span;
        rel->index.set = 1;
    }
    st = c4_validate_optional_strings(ctx, args, count, pos_count, required, keys, opt);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    MmdC4StringField *fields = is_index ? &rel->tags : &rel->techn;
    st = c4_apply_optional_strings(ctx, args, count, pos_count, required, keys, opt, fields);
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    rel->kind = c4_rel_kind(lit);
    rel->direction_hint = c4_dir_hint(lit);
    size_t call_end = ctx->p.pos; st = c4_finish_call(&ctx->p, c4_line_end(&ctx->p, ctx->p.pos));
    if (st != MMD_OK) { c4_clear_args_ex(args, count); c4_free_ctx(ctx); return st; }
    rel->span.begin = call_start;
    rel->span.end = call_end;
    c4_clear_args_ex(args, count);
    return MMD_OK;
}
/* C4_PARSE_BODY_PART6 */
static const char *const c4_keys_update_elem[] = {"bgColor","fontColor","borderColor","shadowing","shape","sprite","techn","legendText","legendSprite"};
static const char *const c4_keys_update_rel[] = {"textColor","lineColor","offsetX","offsetY"};
static MmdStatus c4_set_num_field_local(MmdChartParser *p,MmdC4NumberField *f,double v,MmdSpan span){if(f->set)return c4_fail(p,MMD_SYNTAX,span.begin,span.end,"duplicate field");f->value=v;f->span=span;f->set=1;return MMD_OK;}
static MmdStatus c4_parse_update_element(C4Ctx *ctx,size_t call_start){const char *const *keys=c4_keys_update_elem;C4ArgEx args[MMD_MAX_C4_ARGS];size_t count=0,pos_count=0;MmdStatus st;MmdC4Update u;memset(&u,0,sizeof(u));u.target_index=SIZE_MAX;u.from_index=SIZE_MAX;u.to_index=SIZE_MAX;st=c4_parse_call_args(ctx,args,&count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_validate_call_args(ctx,args,count,1,9,&pos_count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_ensure_array(ctx,(void**)&ctx->updates,&ctx->update_count,&ctx->update_cap,sizeof(MmdC4Update),MMD_MAX_C4_UPDATES);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}ctx->updates[ctx->update_count]=u;ctx->update_count++;MmdC4Update *up=&ctx->updates[ctx->update_count-1];st=c4_take_alias(ctx,&args[0],(char**)&up->target_alias,&up->target_span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}MmdC4StringField *fields=&up->bg_color;int any=0;for(size_t i=1;i<pos_count;i++){if(!args[i].set)continue;size_t idx=i-1;if(idx>=9){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"too many positional arguments");}char *val=args[i].value;args[i].value=NULL;st=c4_set_string_field(&ctx->p,&fields[idx],val,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}any=1;}for(size_t i=0;i<count;i++){if(!args[i].key)continue;int idx=c4_find_key(keys,9,args[i].key);if(idx<0){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"unknown argument");}char *val=args[i].value;args[i].value=NULL;st=c4_set_string_field(&ctx->p,&fields[idx],val,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}any=1;}if(!any){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,call_start,ctx->p.pos,"no update values");}size_t call_end=ctx->p.pos;st=c4_finish_call(&ctx->p,c4_line_end(&ctx->p,ctx->p.pos));if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}up->kind=MMD_C4_UPDATE_ELEMENT_STYLE;up->span.begin=call_start;up->span.end=call_end;c4_clear_args_ex(args,count);return MMD_OK;}
static MmdStatus c4_parse_update_rel(C4Ctx *ctx,size_t call_start){const char *const *keys=c4_keys_update_rel;C4ArgEx args[MMD_MAX_C4_ARGS];size_t count=0,pos_count=0;MmdStatus st;MmdC4Update u;memset(&u,0,sizeof(u));u.target_index=SIZE_MAX;u.from_index=SIZE_MAX;u.to_index=SIZE_MAX;st=c4_parse_call_args(ctx,args,&count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_validate_call_args(ctx,args,count,2,4,&pos_count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_ensure_array(ctx,(void**)&ctx->updates,&ctx->update_count,&ctx->update_cap,sizeof(MmdC4Update),MMD_MAX_C4_UPDATES);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}ctx->updates[ctx->update_count]=u;ctx->update_count++;MmdC4Update *up=&ctx->updates[ctx->update_count-1];st=c4_take_alias(ctx,&args[0],(char**)&up->from_alias,&up->from_span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_take_alias(ctx,&args[1],(char**)&up->to_alias,&up->to_span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}MmdC4StringField *sfields=&up->text_color;int any=0;for(size_t i=2;i<pos_count;i++){if(!args[i].set)continue;size_t idx=i-2;if(idx>=4){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"too many positional arguments");}if(idx<2){char *val=args[i].value;args[i].value=NULL;st=c4_set_string_field(&ctx->p,&sfields[idx],val,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}}else{double val;st=c4_parse_double_arg(&ctx->p,&args[i],&val);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_set_num_field_local(&ctx->p,idx==2?&up->offset_x:&up->offset_y,val,args[i].span);free(args[i].value);args[i].value=NULL;if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}}any=1;}for(size_t i=0;i<count;i++){if(!args[i].key)continue;int idx=c4_find_key(keys,4,args[i].key);if(idx<0){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"unknown argument");}if(idx<2){char *val=args[i].value;args[i].value=NULL;st=c4_set_string_field(&ctx->p,&sfields[idx],val,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}}else{double val;st=c4_parse_double_arg(&ctx->p,&args[i],&val);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_set_num_field_local(&ctx->p,idx==2?&up->offset_x:&up->offset_y,val,args[i].span);free(args[i].value);args[i].value=NULL;if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}}any=1;}if(!any){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,call_start,ctx->p.pos,"no update values");}size_t call_end=ctx->p.pos;st=c4_finish_call(&ctx->p,c4_line_end(&ctx->p,ctx->p.pos));if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}up->kind=MMD_C4_UPDATE_REL_STYLE;up->span.begin=call_start;up->span.end=call_end;c4_clear_args_ex(args,count);return MMD_OK;}
/* C4_PARSE_BODY_PART7 */
static const char *const c4_keys_update_layout[] = {"c4ShapeInRow","c4BoundaryInRow"};
static MmdStatus c4_set_uint_field_local(MmdChartParser *p,MmdC4UintField *f,uint32_t v,MmdSpan span){if(f->set)return c4_fail(p,MMD_SYNTAX,span.begin,span.end,"duplicate field");f->value=v;f->span=span;f->set=1;return MMD_OK;}
static MmdStatus c4_parse_update_layout(C4Ctx *ctx,size_t call_start){const char *const *keys=c4_keys_update_layout;C4ArgEx args[MMD_MAX_C4_ARGS];size_t count=0,pos_count=0;MmdStatus st;MmdC4Update u;memset(&u,0,sizeof(u));u.target_index=SIZE_MAX;u.from_index=SIZE_MAX;u.to_index=SIZE_MAX;st=c4_parse_call_args(ctx,args,&count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_validate_call_args(ctx,args,count,0,2,&pos_count);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_ensure_array(ctx,(void**)&ctx->updates,&ctx->update_count,&ctx->update_cap,sizeof(MmdC4Update),MMD_MAX_C4_UPDATES);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}ctx->updates[ctx->update_count]=u;ctx->update_count++;MmdC4Update *up=&ctx->updates[ctx->update_count-1];unsigned int used=0;int any=0;for(size_t i=0;i<pos_count;i++){if(!args[i].set)continue;size_t idx=i;if(idx>=2){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"too many positional arguments");}if(used&(1u<<(unsigned)idx)){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"duplicate field");}uint32_t v;st=c4_parse_uint_arg(&ctx->p,&args[i],1,256,&v);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_set_uint_field_local(&ctx->p,idx==0?&up->c4_shape_in_row:&up->c4_boundary_in_row,v,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}used|=1u<<(unsigned)idx;any=1;}for(size_t i=0;i<count;i++){if(!args[i].key)continue;int idx=c4_find_key(keys,2,args[i].key);if(idx<0){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"unknown argument");}if(used&(1u<<(unsigned)idx)){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,args[i].span.begin,args[i].span.end,"duplicate field");}uint32_t v;st=c4_parse_uint_arg(&ctx->p,&args[i],1,256,&v);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}st=c4_set_uint_field_local(&ctx->p,idx==0?&up->c4_shape_in_row:&up->c4_boundary_in_row,v,args[i].span);if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}used|=1u<<(unsigned)idx;any=1;}if(!any){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return c4_fail(&ctx->p,MMD_SYNTAX,call_start,ctx->p.pos,"no update values");}size_t call_end=ctx->p.pos;st=c4_finish_call(&ctx->p,c4_line_end(&ctx->p,ctx->p.pos));if(st!=MMD_OK){c4_clear_args_ex(args,count);c4_free_ctx(ctx);return st;}up->kind=MMD_C4_UPDATE_LAYOUT_CONFIG;up->span.begin=call_start;up->span.end=call_end;c4_clear_args_ex(args,count);return MMD_OK;}
/* C4_PARSE_BODY_PART8 */
static MmdStatus c4_skip_blanks(C4Ctx *ctx) {
    MmdChartParser *p = &ctx->p;
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == 32 || c == 9 || c == 10 || c == 13) { p->pos++; continue; }
        if (c == 37 && p->pos + 1 < p->len && p->s[p->pos + 1] == 37) { if (p->pos + 2 < p->len && p->s[p->pos + 2] == 123) return c4_fail(p, MMD_UNSUPPORTED, p->pos, p->pos, 0); mmd_chart_skip_line(p); continue; }
        break;
    }
    return MMD_OK;
}
static MmdStatus c4_read_kw(C4Ctx *ctx, char *lit, size_t cap) {
    MmdChartParser *p = &ctx->p;
    size_t b = p->pos;
    if (b >= p->len) return c4_fail(p, MMD_SYNTAX, b, b, "invalid declaration");
    if (p->s[b] == '!') return c4_fail(p, MMD_UNSUPPORTED, b, b + 1, "unsupported directive");
    if (!c4_is_id_start(p->s[b])) return c4_fail(p, MMD_SYNTAX, b, b, "invalid declaration");
    size_t e = b + 1;
    while (e < p->len && c4_is_id_char(p->s[e])) e++;
    if (e - b >= cap) return c4_fail(p, MMD_SYNTAX, b, e, "declaration too long");
    memcpy(lit, p->s + b, e - b);
    lit[e - b] = 0;
    p->pos = e;
    return MMD_OK;
}
static int c4_unsupported_kw(const char *lit) {
    if (strncmp(lit, "Lay_", 4) == 0) return 1;
    if (strcmp(lit, "AddElementTag") == 0 || strcmp(lit, "AddRelTag") == 0 || strcmp(lit, "SHOW_LEGEND") == 0 || strcmp(lit, "direction") == 0) return 1;
    return 0;
}
static MmdStatus c4_open_boundary(C4Ctx *ctx, size_t bidx) {
    MmdChartParser *p = &ctx->p;
    size_t le = c4_line_end(p, p->pos), open_le = 0, open_pos = 0;
    while (p->pos < le && c4_is_sp(p->s[p->pos])) p->pos++;
    if (p->pos < le && p->s[p->pos] == 123) { open_pos = p->pos; p->pos++; open_le = le; }
    else if (p->pos < le && p->s[p->pos] == 37 && p->pos + 1 < le && p->s[p->pos + 1] == 37) {
        if (p->pos + 2 < le && p->s[p->pos + 2] == 123) return c4_fail(p, MMD_UNSUPPORTED, p->pos, le, "directive");
        mmd_chart_skip_line(p); MmdStatus st = c4_skip_blanks(ctx); if (st != MMD_OK) return st;
        if (p->pos >= p->len || p->s[p->pos] != 123) return c4_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing {");
        open_pos = p->pos; p->pos++; open_le = c4_line_end(p, p->pos);
    } else if (p->pos < le) return c4_fail(p, MMD_SYNTAX, p->pos, le, "missing {");
    else { MmdStatus st = c4_skip_blanks(ctx); if (st != MMD_OK) return st;
        if (p->pos >= p->len || p->s[p->pos] != 123) return c4_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing {");
        open_pos = p->pos; p->pos++; open_le = c4_line_end(p, p->pos);
    }
    /* After opening a boundary, only whitespace, an empty block, or a normal comment may remain on the same line. */
    /* A child declaration on the same line is rejected; children are parsed on later lines. */
    /* The closing brace of an empty block is left for the main loop so block_span.begin stays at {. */
    if (open_le) { while (p->pos < open_le && c4_is_sp(p->s[p->pos])) p->pos++; if (p->pos < open_le) { if (p->s[p->pos] == 125) {} else if (p->s[p->pos] == 37 && p->pos + 1 < open_le && p->s[p->pos + 1] == 37) { if (p->pos + 2 < open_le && p->s[p->pos + 2] == 123) return c4_fail(p, MMD_UNSUPPORTED, p->pos, open_le, "directive"); mmd_chart_skip_line(p); } else return c4_fail(p, MMD_SYNTAX, p->pos, open_le, "child on same line"); } }
    if (ctx->block_depth >= MMD_MAX_C4_NESTING_DEPTH) return c4_fail(p, MMD_LIMIT, p->pos, p->pos, "nesting too deep");
    ctx->boundary_stack[ctx->depth++] = bidx;
    ctx->block_is_node[ctx->block_depth++] = 0;
    ctx->boundaries[bidx].block_span.begin = open_pos;
    /* The boundary is now open; the main loop will parse or close it on subsequent lines. */
    /* Normal comments after the opening brace were skipped above; directives are rejected. */
    return MMD_OK;
}static MmdStatus c4_close_boundary(C4Ctx *ctx) {
    MmdChartParser *p = &ctx->p;
    if (ctx->block_depth == 0) return c4_fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected }");
    if (ctx->block_is_node[ctx->block_depth - 1]) {
        if (ctx->node_depth == 0) return c4_fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected }");
        size_t eidx = ctx->node_stack[--ctx->node_depth];
        ctx->block_depth--;
        ctx->elements[eidx].span.end = p->pos + 1;
        p->pos++;
        return c4_finish_call(p, c4_line_end(p, p->pos));
    }
    if (ctx->depth == 0) return c4_fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected }");
    size_t bidx = ctx->boundary_stack[--ctx->depth];
    ctx->block_depth--;
    ctx->boundaries[bidx].block_span.end = p->pos + 1;
    ctx->boundaries[bidx].span.end = p->pos + 1;
    p->pos++;
    return c4_finish_call(p, c4_line_end(p, p->pos));
}
static MmdStatus c4_resolve_endpoint(C4Ctx *ctx, const char *alias, MmdSpan span, size_t *idx, MmdC4EndpointKind *kind) {
    if (!alias) return c4_fail(&ctx->p, MMD_SYNTAX, span.begin, span.end, "missing alias");
    size_t i = c4_find_alias(ctx->element_aliases, ctx->element_alias_count, alias);
    if (i != SIZE_MAX) { *idx = i; *kind = MMD_C4_ENDPOINT_ELEMENT; return MMD_OK; }
    i = c4_find_alias(ctx->boundary_aliases, ctx->boundary_alias_count, alias);
    if (i != SIZE_MAX) { *idx = i; *kind = MMD_C4_ENDPOINT_BOUNDARY; return MMD_OK; }
    return c4_fail(&ctx->p, MMD_SYNTAX, span.begin, span.end, "unresolved alias");
}
static MmdStatus c4_resolve_refs(C4Ctx *ctx) {
    for (size_t i = 0; i < ctx->relation_count; i++) {
        MmdC4Relation *r = &ctx->relations[i];
        MmdStatus st = c4_resolve_endpoint(ctx, r->from_alias, r->from_span, &r->from_index, &r->from_kind);
        if (st != MMD_OK) return st;
        st = c4_resolve_endpoint(ctx, r->to_alias, r->to_span, &r->to_index, &r->to_kind);
        if (st != MMD_OK) return st;
    }
    for (size_t i = 0; i < ctx->update_count; i++) {
        MmdC4Update *u = &ctx->updates[i];
        MmdC4EndpointKind dummy = MMD_C4_ENDPOINT_NONE;
        if (u->kind == MMD_C4_UPDATE_ELEMENT_STYLE) {
            MmdStatus st = c4_resolve_endpoint(ctx, u->target_alias, u->target_span, &u->target_index, &dummy);
            if (st != MMD_OK) return st;
        } else if (u->kind == MMD_C4_UPDATE_REL_STYLE) {
            MmdC4EndpointKind from_kind = MMD_C4_ENDPOINT_NONE, to_kind = MMD_C4_ENDPOINT_NONE; MmdStatus st = c4_resolve_endpoint(ctx, u->from_alias, u->from_span, &u->from_index, &from_kind);
            if (st != MMD_OK) return st;
            st = c4_resolve_endpoint(ctx, u->to_alias, u->to_span, &u->to_index, &to_kind);
            if (st != MMD_OK) return st;
            int found = 0;
            for (size_t j = 0; j < ctx->relation_count; j++) {
                if (ctx->relations[j].from_index == u->from_index && ctx->relations[j].to_index == u->to_index && ctx->relations[j].from_kind == from_kind && ctx->relations[j].to_kind == to_kind) { found = 1; break; }
            }
            if (!found) return c4_fail(&ctx->p, MMD_SYNTAX, u->span.begin, u->span.end, "no matching relation");
        }
    }
    return MMD_OK;
}
static MmdStatus c4_finish_diagram(C4Ctx *ctx) {
    if (ctx->depth != 0 || ctx->node_depth != 0 || ctx->block_depth != 0) return c4_fail(&ctx->p, MMD_SYNTAX, ctx->p.pos, ctx->p.pos, "unclosed block");
    MmdStatus st = c4_resolve_refs(ctx);
    if (st != MMD_OK) return st;
    ctx->d->elements = ctx->elements;
    ctx->d->element_count = ctx->element_count;
    ctx->d->boundaries = ctx->boundaries;
    ctx->d->boundary_count = ctx->boundary_count;
    ctx->d->relations = ctx->relations;
    ctx->d->relation_count = ctx->relation_count;
    ctx->d->updates = ctx->updates;
    ctx->d->update_count = ctx->update_count;
    ctx->elements = NULL; ctx->element_count = 0; ctx->element_cap = 0;
    ctx->boundaries = NULL; ctx->boundary_count = 0; ctx->boundary_cap = 0;
    ctx->relations = NULL; ctx->relation_count = 0; ctx->relation_cap = 0;
    ctx->updates = NULL; ctx->update_count = 0; ctx->update_cap = 0;
    c4_free_aliases(ctx->element_aliases, ctx->element_alias_count);
    ctx->element_aliases = NULL; ctx->element_alias_count = 0; ctx->element_alias_cap = 0;
    c4_free_aliases(ctx->boundary_aliases, ctx->boundary_alias_count);
    ctx->boundary_aliases = NULL; ctx->boundary_alias_count = 0; ctx->boundary_alias_cap = 0;
    return MMD_OK;
}
/* C4_PARSE_BODY_PART9 */
MmdStatus mmd_c4_parse(const char *utf8, size_t length, size_t header_pos, MmdC4Diagram **out, MmdDiagnostic *diag) {
    if (out) *out = NULL;
    C4Ctx ctx;
    memset(&ctx, 0, sizeof(ctx));
    mmd_chart_parser_init(&ctx.p, utf8, length, diag);
    const char *hdrs[] = {"C4Context","C4Container","C4Component","C4Dynamic","C4Deployment"};
    MmdC4Kind kind = MMD_C4_CONTEXT;
    size_t hlen = 0;
    for (int i = 0; i < 5; i++) {
        if (c4_starts(&ctx.p, header_pos, hdrs[i])) { kind = (MmdC4Kind)i; hlen = strlen(hdrs[i]); break; }
    }
    if (hlen == 0 || header_pos + hlen > length) return c4_fail(&ctx.p, MMD_UNSUPPORTED, header_pos, header_pos, "bad header");
    size_t after = header_pos + hlen;
    if (after < length) {
        unsigned char c = (unsigned char)ctx.p.s[after];
        if (!(c == 10 || c == 13 || c == 32 || c == 9 || (c == 37 && after + 1 < length && ctx.p.s[after + 1] == 37)))
            return c4_fail(&ctx.p, MMD_UNSUPPORTED, header_pos, after, "unsupported header");
    }
    ctx.p.pos = after;
    size_t le = c4_line_end(&ctx.p, ctx.p.pos);
    MmdStatus hst = c4_finish_call(&ctx.p, le);
    if (hst != MMD_OK) return hst;
    ctx.d = (MmdC4Diagram *)malloc(sizeof(MmdC4Diagram));
    if (!ctx.d) return c4_fail(&ctx.p, MMD_NO_MEMORY, 0, 0, "out of memory");
    memset(ctx.d, 0, sizeof(*ctx.d));
    ctx.d->kind = kind;
    MmdStatus st = mmd_chart_parse_meta_lines(&ctx.p, &ctx.d->meta);
    if (st != MMD_OK) { mmd_chart_free_meta(&ctx.d->meta); free(ctx.d); return st; }
    char lit[64];
    while (1) {
        if (ctx.depth == 0 && ctx.node_depth == 0) {
            st = mmd_chart_parse_meta_lines(&ctx.p, &ctx.d->meta);
            if (st != MMD_OK) break;
        }
        st = c4_skip_blanks(&ctx);
        if (st != MMD_OK) break;
        if (ctx.p.pos >= ctx.p.len) break;
        if (ctx.p.s[ctx.p.pos] == 125) { st = c4_close_boundary(&ctx); if (st != MMD_OK) break; continue; }
        size_t call_begin = ctx.p.pos;
        st = c4_read_kw(&ctx, lit, sizeof(lit));
        if (st != MMD_OK) break;
        if (c4_unsupported_kw(lit)) { st = c4_fail(&ctx.p, MMD_UNSUPPORTED, call_begin, ctx.p.pos, "unsupported"); break; }
        if (c4_is_element_kw(lit)) {
            st = c4_parse_element(&ctx, lit, call_begin);
            if (st != MMD_OK) break;
        } else if (c4_is_boundary_kw(lit)) {
            st = c4_parse_boundary(&ctx, lit, call_begin);
            if (st != MMD_OK) break;
            st = c4_open_boundary(&ctx, ctx.boundary_count - 1);
            if (st != MMD_OK) break;
        } else if (c4_is_node_kw(lit)) {
            st = c4_parse_element(&ctx, lit, call_begin);
            if (st != MMD_OK) break;
        } else if (c4_is_rel_kw(lit) || strcmp(lit, "RelIndex") == 0) {
            st = c4_parse_relation(&ctx, lit, call_begin);
            if (st != MMD_OK) break;
        } else if (strcmp(lit, "UpdateElementStyle") == 0) {
            st = c4_parse_update_element(&ctx, call_begin);
            if (st != MMD_OK) break;
        } else if (strcmp(lit, "UpdateRelStyle") == 0) {
            st = c4_parse_update_rel(&ctx, call_begin);
            if (st != MMD_OK) break;
        } else if (strcmp(lit, "UpdateLayoutConfig") == 0) {
            st = c4_parse_update_layout(&ctx, call_begin);
            if (st != MMD_OK) break;
        } else {
            st = c4_fail(&ctx.p, MMD_SYNTAX, call_begin, ctx.p.pos, "unknown declaration");
            break;
        }
    }
    if (st == MMD_OK) st = c4_finish_diagram(&ctx);
    if (st != MMD_OK) { c4_free_ctx(&ctx); mmd_chart_free_meta(&ctx.d->meta); free(ctx.d); return st; }
    *out = ctx.d;
    return MMD_OK;
}
/* C4_IMPLEMENTATION_END */

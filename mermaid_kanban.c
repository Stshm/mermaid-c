#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* KANBAN_IMPLEMENTATION_START */
static int kb_is_id_start(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'||(c>='0'&&c<='9');}
static int kb_is_id_char(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-';}
static int kb_is_key_char(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-';}
static int kb_is_sp(char c){return c==' '||c==9;}
static int kb_starts(const MmdChartParser *p,size_t at,const char *lit){size_t n=strlen(lit);if(at+n>p->len)return 0;return memcmp(p->s+at,lit,n)==0;}
static MmdStatus kb_fail(MmdChartParser *p,MmdStatus st,size_t b,size_t e,const char*m){return mmd_chart_fail(p,st,b,e,m);}
static size_t kb_line_end(const MmdChartParser *p,size_t at){return mmd_chart_line_end_at(p,at);}
static MmdStatus kb_parse_bracket_label(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;if(b>=p->len||p->s[b]!='[')return kb_fail(p,MMD_SYNTAX,b,b,"missing label");p->pos++;size_t dec=0;while(p->pos<p->len){char c=p->s[p->pos];if(c==10||c==13)break;if(c==92&&p->pos+1<p->len){char d=p->s[p->pos+1];if(d==']'||d==92){dec++;p->pos+=2;continue;}dec+=2;p->pos+=2;continue;}if(c==']'){size_t e=p->pos+1;if(dec>MMD_MAX_LABEL_BYTES)return kb_fail(p,MMD_LIMIT,b,e,"label too long");char*o=(char*)malloc(dec+1);if(!o)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");size_t j=0;for(size_t k=b+1;k<p->pos;k++){char x=p->s[k];if(x==92&&k+1<p->pos){char y=p->s[k+1];if(y==']'||y==92){o[j++]=y;k++;continue;}}o[j++]=x;}o[j]=0;*out=o;span->begin=b;span->end=e;p->pos=e;return MMD_OK;}dec++;p->pos++;}return kb_fail(p,MMD_SYNTAX,b,kb_line_end(p,b),"unclosed label");}
static MmdStatus kb_parse_quoted_value(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;if(b>=p->len)return kb_fail(p,MMD_SYNTAX,b,b,"missing value");char q=p->s[b];if(q!=34&&q!=39)return kb_fail(p,MMD_SYNTAX,b,b,"invalid value");size_t i=b+1,dec=0;while(i<p->len){char c=p->s[i];if(c==10||c==13)break;if(q==34&&c==92&&i+1<p->len){char d=p->s[i+1];if(d==34||d==92){dec++;i+=2;continue;}dec+=2;i+=2;continue;}if(q==39&&c==39&&i+1<p->len&&p->s[i+1]==39){dec++;i+=2;continue;}if(c==q){size_t e=i+1;if(dec>MMD_MAX_LABEL_BYTES)return kb_fail(p,MMD_LIMIT,b,e,"value too long");char*o=(char*)malloc(dec+1);if(!o)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");size_t j=0;for(size_t k=b+1;k<i;k++){char x=p->s[k];if(q==34&&x==92&&k+1<i){char y=p->s[k+1];if(y==34||y==92){o[j++]=y;k++;continue;}}if(q==39&&x==39&&k+1<i&&p->s[k+1]==39){o[j++]=x;k++;continue;}o[j++]=x;}o[j]=0;*out=o;span->begin=b;span->end=e;p->pos=e;return MMD_OK;}dec++;i++;}return kb_fail(p,MMD_SYNTAX,b,kb_line_end(p,b),"unclosed value");}
static MmdStatus kb_parse_bare_value(MmdChartParser *p,char **out,MmdSpan *span){size_t b=p->pos;while(p->pos<p->len){char c=p->s[p->pos];if(c==','||c=='}'||c==10||c==13)break;p->pos++;}size_t e=p->pos;while(e>b&&kb_is_sp(p->s[e-1]))e--;if(e==b)return kb_fail(p,MMD_SYNTAX,b,b,"missing value");if(e-b>MMD_MAX_LABEL_BYTES)return kb_fail(p,MMD_LIMIT,b,e,"value too long");if(p->s[b]=='['||p->s[b]=='{'||p->s[b]=='(')return kb_fail(p,MMD_UNSUPPORTED,b,e,"structured value");char*o=(char*)malloc(e-b+1);if(!o)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");memcpy(o,p->s+b,e-b);o[e-b]=0;*out=o;span->begin=b;span->end=e;return MMD_OK;}
static MmdStatus kb_parse_metadata(MmdChartParser *p,MmdKanbanMetadata **out,size_t *count,size_t *cap,size_t *total,MmdSpan *meta_span){meta_span->begin=meta_span->end=0;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len||p->s[p->pos]!='@')return MMD_OK;size_t b=p->pos;p->pos++;if(p->pos>=p->len||p->s[p->pos]!='{')return kb_fail(p,MMD_SYNTAX,b,b,"missing metadata brace");p->pos++;size_t local=0;while(1){while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;if(p->pos<p->len&&p->s[p->pos]=='}'){p->pos++;break;}if(local>=MMD_MAX_KANBAN_METADATA_PER_ITEM||*total>=MMD_MAX_KANBAN_METADATA_TOTAL)return kb_fail(p,MMD_LIMIT,b,p->pos,"metadata limit");if(p->pos>=p->len)return kb_fail(p,MMD_SYNTAX,b,p->pos,"unclosed metadata");if(!((p->s[p->pos]>='a'&&p->s[p->pos]<='z')||(p->s[p->pos]>='A'&&p->s[p->pos]<='Z')||p->s[p->pos]=='_'))return kb_fail(p,MMD_SYNTAX,p->pos,p->pos,"invalid metadata key");size_t kb=p->pos;while(p->pos<p->len&&kb_is_key_char(p->s[p->pos]))p->pos++;size_t ke=p->pos;if(p->pos-kb>MMD_MAX_ID_BYTES)return kb_fail(p,MMD_LIMIT,kb,p->pos,"key too long");char*key=(char*)malloc(p->pos-kb+1);if(!key)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");memcpy(key,p->s+kb,p->pos-kb);key[p->pos-kb]=0;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len||p->s[p->pos]!=':'){free(key);return kb_fail(p,MMD_SYNTAX,p->pos,p->pos,"missing metadata colon");}p->pos++;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;char*val=NULL;MmdSpan vspan;MmdStatus st;if(p->pos<p->len&&(p->s[p->pos]==34||p->s[p->pos]==39))st=kb_parse_quoted_value(p,&val,&vspan);else st=kb_parse_bare_value(p,&val,&vspan);if(st!=MMD_OK){free(key);if(val)free(val);return st;}if(*count==*cap){size_t nc=*cap?*cap*2:8;MmdKanbanMetadata*nm=(MmdKanbanMetadata*)realloc(*out,nc*sizeof(*nm));if(!nm){free(key);free(val);return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");}*out=nm;*cap=nc;}(*out)[*count].key=key;(*out)[*count].value=val;(*out)[*count].span.begin=kb;(*out)[*count].span.end=vspan.end;(*out)[*count].key_span.begin=kb;(*out)[*count].key_span.end=ke;(*out)[*count].value_span.begin=vspan.begin;(*out)[*count].value_span.end=vspan.end;(*count)++;(*total)++;local++;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;if(p->pos<p->len&&p->s[p->pos]==','){p->pos++;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;if(p->pos>=p->len||p->s[p->pos]=='}'){return kb_fail(p,MMD_SYNTAX,p->pos,p->pos,"trailing comma");}continue;}if(p->pos<p->len&&p->s[p->pos]=='}'){p->pos++;break;}return kb_fail(p,MMD_SYNTAX,p->pos,p->pos,"invalid metadata");}meta_span->begin=b;meta_span->end=p->pos;return MMD_OK;}static void kb_set_known(MmdKanbanMetadata *md,size_t first,size_t count,size_t *assigned,size_t *ticket,size_t *priority,MmdKanbanPriority *prio){*assigned=*ticket=*priority=SIZE_MAX;*prio=MMD_KANBAN_PRIORITY_UNSET;for(size_t i=first;i<first+count;i++){const char*k=md[i].key;if(strcmp(k,"assigned")==0&&*assigned==SIZE_MAX)*assigned=i;else if(strcmp(k,"ticket")==0&&*ticket==SIZE_MAX)*ticket=i;else if(strcmp(k,"priority")==0&&*priority==SIZE_MAX){*priority=i;const char*v=md[i].value;if(strcmp(v,"Very High")==0)*prio=MMD_KANBAN_PRIORITY_VERY_HIGH;else if(strcmp(v,"High")==0)*prio=MMD_KANBAN_PRIORITY_HIGH;else if(strcmp(v,"Medium")==0)*prio=MMD_KANBAN_PRIORITY_MEDIUM;else if(strcmp(v,"Low")==0)*prio=MMD_KANBAN_PRIORITY_LOW;else if(strcmp(v,"Very Low")==0)*prio=MMD_KANBAN_PRIORITY_VERY_LOW;else *prio=MMD_KANBAN_PRIORITY_UNKNOWN;}}}void mmd_kanban_free(MmdKanbanDiagram *kanban){if(!kanban)return;for(size_t i=0;i<kanban->column_count;i++){free((void*)kanban->columns[i].id);free((void*)kanban->columns[i].label);}for(size_t i=0;i<kanban->card_count;i++){free((void*)kanban->cards[i].id);free((void*)kanban->cards[i].label);}for(size_t i=0;i<kanban->metadata_count;i++){free((void*)kanban->metadata[i].key);free((void*)kanban->metadata[i].value);}free((void*)kanban->columns);free((void*)kanban->cards);free((void*)kanban->metadata);mmd_chart_free_meta(&kanban->meta);free(kanban);}
static MmdStatus kb_scan_bare_label(MmdChartParser *p,size_t lb,size_t le,size_t *label_end,size_t *meta_at,int *has_meta){
    size_t j=lb; char quote=0; *meta_at=0; *has_meta=0; *label_end=le;
    while(j<le){
        char c=p->s[j];
        if(quote){
            if(c==quote){
                if(j+1<le&&p->s[j+1]==quote){j+=2;continue;}
                quote=0;
            }
            j++; continue;
        }
        if(c=='"'){quote=c;j++;continue;}
        if(c=='%'&&j+1<le&&p->s[j+1]=='%'){if(j+2<le&&p->s[j+2]=='{')return kb_fail(p,MMD_UNSUPPORTED,j,le,"directive");*label_end=j;while(*label_end>lb&&kb_is_sp(p->s[*label_end-1]))(*label_end)--;return MMD_OK;}
        if(c=='@'&&j+1<le&&p->s[j+1]=='{'&&(j==lb||kb_is_sp(p->s[j-1]))){
            *meta_at=j; *has_meta=1; *label_end=j;
            while(*label_end>lb&&kb_is_sp(p->s[*label_end-1]))(*label_end)--;
            return MMD_OK;
        }
        j++;
    }
    *label_end=le;
    while(*label_end>lb&&kb_is_sp(p->s[*label_end-1]))(*label_end)--;
    return MMD_OK;
}
static MmdStatus kb_parse_item_fields(MmdChartParser *p,size_t ls,size_t le,char **id,MmdSpan *id_span,char **label,MmdSpan *label_span,MmdSpan *item_span,MmdSpan *meta_span,MmdKanbanMetadata **md,size_t *md_count,size_t *md_cap,size_t *md_total){
    *id=NULL; id_span->begin=id_span->end=0; *label=NULL; label_span->begin=label_span->end=0; item_span->begin=0; item_span->end=0; meta_span->begin=meta_span->end=0;
    size_t i=ls; while(i<le&&kb_is_sp(p->s[i]))i++; if(i>=le||(i+1<le&&p->s[i]==37&&p->s[i+1]==37))return MMD_OK; item_span->begin=i; item_span->end=i;
    const char*cmds[]={"style","classDef","click","direction"}; for(int c=0;c<4;c++){size_t n=strlen(cmds[c]); if(kb_starts(p,i,cmds[c])&&(i+n>=le||kb_is_sp(p->s[i+n])||p->s[i+n]==64))return kb_fail(p,MMD_UNSUPPORTED,i,le,"unsupported command");}
    p->pos=i; char*lab=NULL; MmdSpan lab_span; lab_span.begin=lab_span.end=0; char*idp=NULL; MmdSpan idsp; idsp.begin=idsp.end=0; MmdStatus st; size_t before_md=*md_count;
    if(p->s[i]==91){ st=kb_parse_bracket_label(p,&lab,&lab_span); if(st!=MMD_OK)return st; if(lab&&lab[0]==0){free(lab);return kb_fail(p,MMD_SYNTAX,lab_span.begin,lab_span.end,"empty label");} }
    else if(kb_is_id_start(p->s[i])){
        size_t b=i,e=i+1; while(e<le&&kb_is_id_char(p->s[e]))e++;
        if(e<le&&p->s[e]==91){
            if(e-b>MMD_MAX_ID_BYTES)return kb_fail(p,MMD_LIMIT,b,e,"id too long");
            idp=(char*)malloc(e-b+1); if(!idp)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory"); memcpy(idp,p->s+b,e-b); idp[e-b]=0; idsp.begin=b; idsp.end=e; p->pos=e; st=kb_parse_bracket_label(p,&lab,&lab_span); if(st!=MMD_OK){free(idp);return st;}
        } else if(e<le && (p->s[e]=='{' || p->s[e]=='(' || p->s[e]=='[' || p->s[e]=='<' || p->s[e]=='>' || p->s[e]=='|' || p->s[e]=='/')) {
            return kb_fail(p,MMD_UNSUPPORTED,e,le,"unsupported shape");
        } else {
            size_t label_end, meta_at; int has_meta; st=kb_scan_bare_label(p,i,le,&label_end,&meta_at,&has_meta); if(st!=MMD_OK)return st;
            if(label_end==i)return kb_fail(p,MMD_SYNTAX,i,label_end,"empty label");
            if(label_end-i>MMD_MAX_LABEL_BYTES)return kb_fail(p,MMD_LIMIT,i,label_end,"label too long");
            lab=(char*)malloc(label_end-i+1); if(!lab)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory"); memcpy(lab,p->s+i,label_end-i); lab[label_end-i]=0; lab_span.begin=i; lab_span.end=label_end; p->pos=label_end;
            if(has_meta){p->pos=meta_at; st=kb_parse_metadata(p,md,md_count,md_cap,md_total,meta_span); if(st!=MMD_OK){free(lab);return st;}}
        }
    } else {
        size_t label_end, meta_at; int has_meta; st=kb_scan_bare_label(p,i,le,&label_end,&meta_at,&has_meta); if(st!=MMD_OK)return st;
        if(label_end==i)return kb_fail(p,MMD_SYNTAX,i,label_end,"empty label");
        if(label_end-i>MMD_MAX_LABEL_BYTES)return kb_fail(p,MMD_LIMIT,i,label_end,"label too long");
        lab=(char*)malloc(label_end-i+1); if(!lab)return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory"); memcpy(lab,p->s+i,label_end-i); lab[label_end-i]=0; lab_span.begin=i; lab_span.end=label_end; p->pos=label_end;
        if(has_meta){p->pos=meta_at; st=kb_parse_metadata(p,md,md_count,md_cap,md_total,meta_span); if(st!=MMD_OK){free(lab);return st;}}
    }
    item_span->end=p->pos; if(p->s[i]==91||idp){ while(p->pos<le&&kb_is_sp(p->s[p->pos]))p->pos++; if(p->pos<le&&p->s[p->pos]==64){st=kb_parse_metadata(p,md,md_count,md_cap,md_total,meta_span); if(st!=MMD_OK){free(lab);free(idp);return st;} item_span->end=p->pos;} }
    for(size_t a=before_md;a<*md_count;a++)for(size_t b=a+1;b<*md_count;b++)if(strcmp((*md)[a].key,(*md)[b].key)==0){free(lab);free(idp);return kb_fail(p,MMD_SYNTAX,(*md)[b].span.begin,(*md)[b].span.end,"duplicate metadata key");}
    while (p->pos < le && kb_is_sp(p->s[p->pos])) { p->pos++; }
    if (p->pos + 1 < le && p->s[p->pos] == 37 && p->s[p->pos + 1] == 37) { if (p->pos + 2 < le && p->s[p->pos + 2] == '{') { free(lab); free(idp); return kb_fail(p, MMD_UNSUPPORTED, p->pos, le, "directive"); } p->pos = le; }
    if (p->pos < le) { free(lab); free(idp); return kb_fail(p, MMD_SYNTAX, p->pos, le, "extra text"); }
    *id = idp; *id_span = idsp; *label = lab; *label_span = lab_span; return MMD_OK;
}
static MmdStatus kb_parse_frontmatter(MmdChartParser *p,MmdChartMeta *meta){size_t save=p->pos;while(p->pos<p->len&&kb_is_sp(p->s[p->pos]))p->pos++;size_t start=p->pos;if(start+2>=p->len||p->s[start]!='-'||p->s[start+1]!='-'||p->s[start+2]!='-'){p->pos=save;return MMD_OK;}size_t i=start+3;int closed=0;while(i<p->len){if((i==start+3||p->s[i-1]==10||p->s[i-1]==13)&&i+2<p->len&&p->s[i]=='-'&&p->s[i+1]=='-'&&p->s[i+2]=='-'){i+=3;if(i<p->len&&(p->s[i]==10||p->s[i]==13))i++;closed=1;break;}i++;}if(!closed){p->pos=save;return kb_fail(p,MMD_SYNTAX,start,p->len,"unterminated frontmatter");}char*fm=(char*)malloc(i-start+1);if(!fm){p->pos=save;return kb_fail(p,MMD_NO_MEMORY,0,0,"out of memory");}memcpy(fm,p->s+start,i-start);fm[i-start]=0;free((void*)meta->frontmatter);meta->frontmatter=fm;meta->frontmatter_span.begin=start;meta->frontmatter_span.end=i;p->pos=i;return MMD_OK;}
MmdStatus mmd_kanban_parse(const char *utf8, size_t length, size_t header_pos, MmdKanbanDiagram **out, MmdDiagnostic *diag) { const char kanban_lit[] = {'k','a','n','b','a','n',0};
MmdChartParser p; MmdKanbanDiagram *d; MmdStatus st;
size_t ci=SIZE_MAX,ki=SIZE_MAX,cur=SIZE_MAX,col_cap=0,card_cap=0,md_cap=0,md_total=0,first_md,added_md;
char *id,*lab; MmdSpan idsp,labsp,itsp,metasp;
if (out) *out = NULL;
mmd_chart_parser_init(&p,utf8,length,diag);
if (!kb_starts(&p,header_pos,kanban_lit) || header_pos+6>length) return kb_fail(&p,MMD_SYNTAX,header_pos,header_pos,0);
p.pos=header_pos+6;
while (p.pos<p.len && kb_is_sp(p.s[p.pos])) p.pos++;
if (p.pos<p.len && p.s[p.pos]!=10 && p.s[p.pos]!=13 && !(p.pos+1<p.len && p.s[p.pos]==37 && p.s[p.pos+1]==37)) return kb_fail(&p,MMD_SYNTAX,p.pos,kb_line_end(&p,p.pos),0);
if (p.pos+1<p.len && p.s[p.pos]==37 && p.s[p.pos+1]==37) { if (p.pos+2<p.len && p.s[p.pos+2]==123) return kb_fail(&p,MMD_UNSUPPORTED,p.pos,kb_line_end(&p,p.pos),0); mmd_chart_skip_line(&p); }
d=(MmdKanbanDiagram*)malloc(sizeof(*d));
if (!d) return kb_fail(&p,MMD_NO_MEMORY,0,0,0);
memset(d,0,sizeof(*d));
while (p.pos<p.len) { if (p.s[p.pos]==10 || p.s[p.pos]==13) { mmd_chart_skip_line(&p); continue; } size_t save=p.pos; while (p.pos<p.len && kb_is_sp(p.s[p.pos])) p.pos++; if (p.pos<p.len && (p.s[p.pos]==10 || p.s[p.pos]==13)) { mmd_chart_skip_line(&p); continue; } if (p.pos+1<p.len && p.s[p.pos]==37 && p.s[p.pos+1]==37) { if (p.pos+2<p.len && p.s[p.pos+2]==123) return kb_fail(&p,MMD_UNSUPPORTED,p.pos,kb_line_end(&p,p.pos),0); mmd_chart_skip_line(&p); continue; } p.pos=save; break; }
st=kb_parse_frontmatter(&p,&d->meta);
if (st!=MMD_OK) { mmd_kanban_free(d); return st; }
/* header-level chart metadata is parsed in the body loop to preserve indentation */
/* do not call mmd_chart_parse_meta_lines here because it may consume leading spaces */
/* of the first Kanban item line and break column/card indentation detection */

while (p.pos<p.len) {
if (p.s[p.pos]==10 || p.s[p.pos]==13) { mmd_chart_skip_line(&p); continue; }
size_t save=p.pos;
size_t line_end=kb_line_end(&p,save);
size_t first=save;
while (first<line_end && kb_is_sp(p.s[first])) first++;
if (first>=line_end || (first+1<line_end && p.s[first]==37 && p.s[first+1]==37)) { if (first+2<line_end && p.s[first+2]==123) { mmd_kanban_free(d); return kb_fail(&p,MMD_UNSUPPORTED,first,line_end,0); } p.pos=line_end; if (p.pos<p.len && (p.s[p.pos]==10 || p.s[p.pos]==13)) mmd_chart_skip_line(&p); continue; }
p.pos=first; st = mmd_chart_parse_meta_lines(&p,&d->meta); if (st != MMD_OK) { mmd_kanban_free(d); return st; }
if (p.pos == first) { p.pos = save; } else { if (p.pos < p.len && (p.s[p.pos]==10 || p.s[p.pos]==13)) mmd_chart_skip_line(&p); else if (p.pos <= line_end) { p.pos = line_end; if (p.pos < p.len && (p.s[p.pos]==10 || p.s[p.pos]==13)) mmd_chart_skip_line(&p); } else { while (p.pos > 0 && p.s[p.pos-1] != 10 && p.s[p.pos-1] != 13) p.pos--; } continue; }
size_t ls=p.pos,le=kb_line_end(&p,ls),i=ls,col=0;
while (i<le && (p.s[i]==32 || p.s[i]==9)) { if (p.s[i]==9) col=(col/4+1)*4; else col++; i++; }
if (col>MMD_MAX_KANBAN_INDENT_COLUMNS) { mmd_kanban_free(d); return kb_fail(&p,MMD_LIMIT,ls,le,0); }
if (i>=le || (i+1<le && p.s[i]==37 && p.s[i+1]==37)) { if (i+2<le && p.s[i+2]==123) { mmd_kanban_free(d); return kb_fail(&p,MMD_UNSUPPORTED,i,le,0); } p.pos=le; continue; }
if (ci==SIZE_MAX) ci=col;
if (col<ci) { mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,ls,le,0); }
first_md=d->metadata_count; id=NULL; lab=NULL;
st=kb_parse_item_fields(&p,ls,le,&id,&idsp,&lab,&labsp,&itsp,&metasp,(MmdKanbanMetadata **)(void *)&d->metadata,&d->metadata_count,&md_cap,&md_total);
if (st!=MMD_OK) { free(id); free(lab); mmd_kanban_free(d); return st; }
added_md=d->metadata_count-first_md;
while (p.pos<le && kb_is_sp(p.s[p.pos])) p.pos++;
if (p.pos<le) {
if (p.pos+1<le && p.s[p.pos]==37 && p.s[p.pos+1]==37) { if (p.pos+2<le && p.s[p.pos+2]==123) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_UNSUPPORTED,p.pos,le,0); } while (p.pos<le && p.s[p.pos]!=10 && p.s[p.pos]!=13) p.pos++; }
else { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,p.pos,le,0); }
}
p.pos=le;
if (p.pos<p.len && (p.s[p.pos]==10 || p.s[p.pos]==13)) mmd_chart_skip_line(&p);
if (!id && !lab) { mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,ls,le,0); }
if (col==ci) {
if (d->column_count>=MMD_MAX_KANBAN_COLUMNS) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_LIMIT,ls,le,0); }
if (id) { for (size_t j=0;j<d->column_count;j++) if (d->columns[j].id && strcmp(d->columns[j].id,id)==0) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,idsp.begin,idsp.end,0); } }
if (d->column_count==col_cap) { size_t nc=col_cap?col_cap*2:8; MmdKanbanColumn*ncols=(MmdKanbanColumn*)realloc((void*)d->columns,nc*sizeof(*ncols)); if (!ncols) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_NO_MEMORY,0,0,0); } d->columns=ncols; col_cap=nc; }
MmdKanbanColumn*c=(MmdKanbanColumn *)(void *)&d->columns[d->column_count];
c->id=id;c->label=lab;c->span=itsp;c->id_span=idsp;c->label_span=labsp;c->metadata_span=metasp;
c->first_card=d->card_count;c->card_count=0;c->first_metadata=first_md;c->metadata_count=added_md;
kb_set_known((MmdKanbanMetadata *)(void *)d->metadata,first_md,added_md,&c->assigned_index,&c->ticket_index,&c->priority_index,&c->priority);
cur=d->column_count; d->column_count++; ki=SIZE_MAX;
} else {
if (cur==SIZE_MAX) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,ls,le,0); }
if (ki==SIZE_MAX) ki=col; else if (col!=ki) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,ls,le,0); }
if (d->card_count>=MMD_MAX_KANBAN_CARDS) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_LIMIT,ls,le,0); }
if (id) { size_t f=d->columns[cur].first_card,e=f+d->columns[cur].card_count; for (size_t j=f;j<e;j++) if (d->cards[j].id && strcmp(d->cards[j].id,id)==0) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_SYNTAX,idsp.begin,idsp.end,0); } }
if (d->card_count==card_cap) { size_t nc=card_cap?card_cap*2:8; MmdKanbanCard*ncards=(MmdKanbanCard*)realloc((void*)d->cards,nc*sizeof(*ncards)); if (!ncards) { free(id); free(lab); mmd_kanban_free(d); return kb_fail(&p,MMD_NO_MEMORY,0,0,0); } d->cards=ncards; card_cap=nc; }
MmdKanbanCard*k=(MmdKanbanCard *)(void *)&d->cards[d->card_count];
k->id=id;k->label=lab;k->span=itsp;k->id_span=idsp;k->label_span=labsp;k->metadata_span=metasp;
k->column=cur;k->first_metadata=first_md;k->metadata_count=added_md;
kb_set_known((MmdKanbanMetadata *)(void *)d->metadata,first_md,added_md,&k->assigned_index,&k->ticket_index,&k->priority_index,&k->priority);
d->card_count++; ((MmdKanbanColumn *)(void *)d->columns)[cur].card_count++;
}
}
if (d->column_count == 0) { mmd_kanban_free(d); return kb_fail(&p, MMD_SYNTAX, length, length, 0); }
*out = d;
return MMD_OK;
}
/* KANBAN_IMPLEMENTATION_END */
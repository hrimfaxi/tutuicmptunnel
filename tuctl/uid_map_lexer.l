%{
#include <stdio.h>
#include <string.h>
#include "log.h"
#include "tuctl.h"
#include "tuparser.h"
#include "uid_map_parser.h"

static char *safe_strdup(const char *s) {
  char *p = strdup(s);
  if (!p) {
    fprintf(stderr, "[Fatal Error] Out of memory in lexer.\n");
    exit(EXIT_FAILURE);
  }
  return p;
}

static int eof_eol_sent = 0;

void uid_map_lexer_reset_eof(void) {
  eof_eol_sent = 0;
}
%}

%option prefix="uid_map_lexer_"
%option yylineno
%option noyywrap
%option nounput
%option noinput

%%

#.*       { /* 忽略注释：匹配 # 到行尾的内容 */ }
[ \t\r]+  { /* 忽略空白符 */ }

[0-9]+   {
  uint8_t uid;
  int err = parse_uid(yytext, &uid);

  if (err) {
    log_error("Invalid UID '%s' at line %d: value out of range or invalid format.", yytext, yylineno);
    return yytext[0];
  }
  uid_map_lexer_lval.ival = (int) uid;
  return INTEGER;
}

[a-zA-Z0-9_.-]+ {
  uid_map_lexer_lval.sval = safe_strdup(yytext);
  return STRING;
}

\n { return EOL; }

<<EOF>> {
  if (eof_eol_sent)
    return 0;
  eof_eol_sent = 1;
  return EOL; /* 容忍最后一行没有结尾换行 */
}

.  { return yytext[0]; /* 返回未知字符以便报错 */ }

%%

// vim: set sw=2 ts=2 expandtab:

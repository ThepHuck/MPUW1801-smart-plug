#include "time_zone.h"
#include "time_zones_data.h"
#include <string.h>
bool nextTimeZone(size_t& position,char (&name)[49],char (&rule)[64]) {
    if(!pgm_read_byte(TIME_ZONE_DATA+position)) return false;
    size_t used=0; char c;
    while((c=pgm_read_byte(TIME_ZONE_DATA+position++))!='\t') {
        if(!c || used>=48) return false;
        name[used++]=c;
    }
    name[used]=0; used=0;
    while((c=pgm_read_byte(TIME_ZONE_DATA+position++))!='\n') {
        if(!c || used>=63) return false;
        rule[used++]=c;
    }
    rule[used]=0; return true;
}
bool findTimeZone(const char* selected,char (&rule)[64]) {
    size_t position=0; char name[49];
    while(nextTimeZone(position,name,rule)) if(!strcmp(selected,name)) return true;
    rule[0]=0; return false;
}

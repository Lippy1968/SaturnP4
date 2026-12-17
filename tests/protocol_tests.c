#include "../main/protocol.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    printer_status_t s;
    // Recorded Saturn S M4000-style output; mixed newline formats handled by UART reader.
    assert(protocol_parse_status("ok B:0/0 X:0.000 Y:0.000 Z:0.000 F:256/256 D:0/0/0", &s));
    assert(s.state==PRINTER_IDLE && s.has_z && s.z_mm==0);
    assert(protocol_parse_status("ok B:0/0 Z:7.500 D:0/1000000/0\r\n", &s));
    assert(s.state==PRINTER_STARTING);
    assert(protocol_parse_status("ok Z:8.150 D:1000/1000000/0", &s));
    assert(s.state==PRINTER_PRINTING && s.current_bytes==1000 && s.has_z);
    assert(fabsf(s.z_mm-8.15f)<.001f);
    assert(protocol_parse_status("ok Z:100.0 D:1000/1000000/1", &s));
    assert(s.state==PRINTER_PAUSED);
    assert(protocol_parse_status("ok D:0/1000000/1", &s));
    assert(s.state==PRINTER_PAUSED);
    assert(!protocol_parse_status("ok", &s) && s.state==PRINTER_UNKNOWN);
    assert(!protocol_parse_status("ok D:0/0", &s));
    assert(!protocol_parse_status("ok D:0/0/1", &s));
    assert(!protocol_parse_status("ok D:2/1/0", &s));
    assert(!protocol_parse_status("ok D:18446744073709551616/1/0", &s));
    assert(!protocol_parse_status("ok D:1/2/2", &s));
    assert(!protocol_parse_status("ok D:1/2/0oops", &s));
    assert(!protocol_parse_status("Error D:0/0/0", &s));
    assert(!protocol_parse_status("ok BAD:0/0/0", &s));
    assert(protocol_parse_status("ok Z:nan D:2/2/0", &s) && !s.has_z);
    assert(protocol_parse_status("ok Z:-0.5 D:1/2/0", &s) && s.has_z);
    assert(protocol_parse_status("ok D:4294967296/8589934592/0", &s));
    assert(s.total_bytes==8589934592ULL);
    char filename[161];
    assert(protocol_parse_filename("ok '/Garden Gnome.ctb'\r\n",filename,sizeof(filename)));
    assert(!strcmp(filename,"Garden Gnome.ctb"));
    assert(!protocol_parse_filename("ok",filename,sizeof(filename)));
    assert(!protocol_parse_filename("ok 'a.ctb' garbage",filename,sizeof(filename)));
    assert(!protocol_parse_filename("ok 'test.ctb'",filename,4));
    assert(protocol_valid_filename("Garden Gnome_01.ctb"));
    assert(protocol_valid_filename("test.CTB"));
    assert(!protocol_valid_filename("../x.ctb"));
    assert(!protocol_valid_filename("/x.ctb"));
    assert(!protocol_valid_filename("x\\y.ctb"));
    assert(!protocol_valid_filename("x' M33.ctb"));
    assert(!protocol_valid_filename("foo\r\nM33.ctb"));
    assert(!protocol_valid_filename(".hidden.ctb"));
    assert(!protocol_valid_filename("CON.ctb"));
    assert(!protocol_valid_filename("COM1.ctb"));
    assert(!protocol_valid_filename("x.gcode"));
    assert(!protocol_valid_filename(""));
    assert(protocol_control_allowed(PRINTER_IDLE,"start"));
    assert(!protocol_control_allowed(PRINTER_UNKNOWN,"start"));
    assert(!protocol_control_allowed(PRINTER_PAUSED,"start"));
    assert(protocol_control_allowed(PRINTER_PRINTING,"pause"));
    assert(protocol_control_allowed(PRINTER_PAUSED,"resume"));
    assert(!protocol_control_allowed(PRINTER_PRINTING,"resume"));
    assert(protocol_control_allowed(PRINTER_STARTING,"cancel"));
    assert(!protocol_control_allowed(PRINTER_UNKNOWN,"cancel"));
    assert(!protocol_control_allowed(PRINTER_IDLE,"reboot"));
    char cmd[180];
    assert(protocol_make_select("Garden Gnome.ctb",cmd,sizeof(cmd)));
    assert(!strcmp(cmd,"M23 /Garden Gnome.ctb"));
    assert(protocol_make_start("Garden Gnome.ctb",cmd,sizeof(cmd)));
    assert(!strcmp(cmd,"M6030 'Garden Gnome.ctb'"));
    assert(!protocol_make_start("x\r\nM33.ctb",cmd,sizeof(cmd)));
    assert(!protocol_make_select("one.ctb",cmd,4));
    // Exercise short arbitrary byte strings, including incomplete D fields.
    const char chars[] = "D:012/ ok'XYZ\r\n";
    unsigned seed=1;
    for (size_t i=0;i<25000;i++){
        char sample[64]; size_t n=i%sizeof(sample);
        for(size_t j=0;j<n;j++){seed=seed*1664525u+1013904223u;sample[j]=chars[(seed>>16)%(sizeof(chars)-1)];}
        sample[n]=0;
        protocol_parse_status(sample,&s);
        protocol_parse_filename(sample,filename,sizeof(filename));
        protocol_valid_filename(sample);
    }
    puts("Protocol tests passed (status, malformed data, filename validation, control gating and 25,000 inputs).");
    return 0;
}

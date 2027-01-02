#include <assert.h>
#include "../walter/main/lte_status.h"

int main(void)
{
    char buf[64];
    assert(!strcmp(registration("+CEREG: 5,1"), "home"));
    assert(!strcmp(registration("+CEREG: 5,5,\"abcd\""), "roaming"));
    assert(!strcmp(registration("+CEREG: 5,3"), "denied"));
    assert(!strcmp(registration("+CEREG: 5,\"abcd\""), "unknown"));
    assert(!strcmp(registration("+CEREG: 5,15"), "unknown"));
    signal_text("+CESQ: 99,99,255,255,19,45", buf, sizeof buf);
    assert(!strcmp(buf, "rsrp_dbm=-96 rsrq_db=-10.5"));
    signal_text("+CESQ: 99,99,255,255,255,255", buf, sizeof buf);
    assert(!strcmp(buf, "rsrp_dbm=unknown rsrq_db=unknown"));
    address_text("+CGPADDR: 1,\"10.0.1.32\"", buf, sizeof buf);
    assert(!strcmp(buf, "10.0.1.32"));
    address_text("+CGPADDR: 1,192.0.2.1", buf, sizeof buf);
    assert(!strcmp(buf, "192.0.2.1"));
    address_text("+CGPADDR: 1,0.0.0.0", buf, sizeof buf);
    assert(!strcmp(buf, "none"));
    address_text("+CGPADDR: 1", buf, sizeof buf);
    assert(!strcmp(buf, "none"));
    buf[0] = 0;
    remember_denial("+CEREG: 5,2", buf, sizeof buf);
    assert(!*buf);
    remember_denial("+CEREG: 3", buf, sizeof buf);
    assert(!strcmp(buf, "denied cause=unknown"));
    remember_denial("+CEREG: 5,3,\"abcd\",\"1234\",7,0,13,,", buf, sizeof buf);
    assert(!strcmp(buf, "denied type=0 cause=13"));
    remember_denial("+CEREG: 3,,,,1,42", buf, sizeof buf);
    remember_denial("+CEREG: 2", buf, sizeof buf);
    assert(!strcmp(buf, "denied type=1 cause=42"));
    OperatorList list = {0};
    append_operators(&list, "+COPS=: (1,\"Test\",\"T\",\"00101\",7)");
    append_operators(&list, "+CEREG: 2");
    append_operators(&list, "+COPS: (3,\"X\",\"X\",\"00102\",7)");
    assert(strstr(list.data, "00101") && strstr(list.data, "00102"));
    assert(!strstr(list.data, "CEREG") && !list.truncated);
    for (int i=0; i<200; ++i) append_operators(&list, "(1,\"Test\",\"T\",\"00101\",7)");
    assert(list.truncated && strlen(list.data) == sizeof list.data - 1);
    char id[7];
    assert(plmn_slot("130184", id) == 1 && !strcmp(id, "311480"));
    assert(plmn_slot("130062", id) == 1 && !strcmp(id, "310260"));
    assert(plmn_slot("00F130", id) == 1 && !strcmp(id, "00103"));
    assert(plmn_slot("FFFFFF", id) == 0);
    assert(plmn_slot("1A0062", id) == -1);
    RadioEvents e = {0};
    radio_event(&e, "+CEREG: 5,2");
    radio_event(&e, "+CEREG: 2");
    radio_event(&e, "+CEREG: 4");
    radio_event(&e, "+CEREG: 5");
    radio_event(&e, "+CSCON: 1,0");
    radio_event(&e, "+CSCON: 1");
    radio_event(&e, "+SQNSEARCHSTEP: 3");
    assert(e.searching == 1 && e.no_cell == 1 && e.registered == 1);
    assert(e.connections == 1 && e.passes == 3);
    cell_summary("+SQNMONI: TAC:2345 CID:0x123 RSRP:-102.0 BAND:13", buf, sizeof buf);
    assert(!strcmp(buf, "BAND:13 RSRP:-102.0"));
    CellList cells = {0};
    add_cell(&cells, "+SQNINS: 0,12,7,\"abc\",\"1111\",\"310410\",5110,0,10,-99,-10");
    add_cell(&cells, "+SQNINS: 0,12,7,0,0,310410,5110,1,10,-98,-9");
    add_cell(&cells, "+SQNINS: 0,12,7,0,0,00101,5035,1,10,-98,-9");
    add_cell(&cells, "+SQNINS: 0,12");
    assert(!strcmp(cells.list, " 310410@5110  00101@5035 "));
    assert(cells.rows == 4 && cells.invalid == 1);
    puts("LTE parsing passed");
}

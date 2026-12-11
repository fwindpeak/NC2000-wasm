#pragma once
#include "comm.h"

extern char * nand_magic;

uint8_t read_nand();
void nand_write(uint8_t);
bool nand_is_ready();

void read_nand0_file();
void read_nand_file();

void write_nand0_file(string file="");
void write_nand_file(string file="");

void clear_nand_status();

const uint8_t* nand_get_raw_data();
size_t nand_get_raw_size();

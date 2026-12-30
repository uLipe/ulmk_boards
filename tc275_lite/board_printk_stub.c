/* SPDX-License-Identifier: MIT */
/*
 * tc275_lite/board_printk_stub.c — kernel printk sink is intentionally empty.
 *
 * ASCLIN0 belongs to board_console. Silicon has no simulator exit hook;
 * integration tests that need ulmk_sim_exit supply their own test I/O.
 */

void ulmk_printk_char_out(char c)
{
	(void)c;
}

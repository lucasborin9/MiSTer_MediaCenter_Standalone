//============================================================================
//
//  MiSTer MediaCenter Standalone: MMC as a normal core (MMC_Core), loaded by
//  the official MiSTer Main from _Utility. Built from the menu core (menu.sv)
//  as the revision mmc_core of this project (mmc_core.qsf).
//
//  Copyright (C) 2017-2020 Sorgelig (menu core)
//
//  This program is free software; you can redistribute it and/or modify it
//  under the terms of the GNU General Public License as published by the Free
//  Software Foundation; either version 2 of the License, or (at your option)
//  any later version.
//
//  This program is distributed in the hope that it will be useful, but WITHOUT
//  ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
//  FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
//  more details.
//
//  You should have received a copy of the GNU General Public License along
//  with this program; if not, write to the Free Software Foundation, Inc.,
//  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
//
//============================================================================
//
// Differences from the menu core:
// - a normal core: no MENU_CORE, its own name (MMCCORE) and joystick buttons;
// - no SDRAM size check, no DDR clearing, no MT32-pi/MIDI;
// - HDMI through the core's own frame buffer outputs (MISTER_FB): the scaler
//   reads the player's pages straight from DDR, as with the menu core.
//
// The picture settings come from the player through a control block in DDR
// (mc_ctl.sv, at 0x23D00000), not from the Main: the official Main knows
// nothing about MiSTer MediaCenter.

module emu
(
	`include "sys/emu_ports.vh"
);

assign ADC_BUS  = 'Z;
assign {UART_RTS, UART_TXD, UART_DTR} = 0;
assign {SD_SCK, SD_MOSI, SD_CS} = 'Z;
assign {SDRAM_DQ, SDRAM_A, SDRAM_BA, SDRAM_CLK, SDRAM_CKE, SDRAM_DQML, SDRAM_DQMH, SDRAM_nWE, SDRAM_nCAS, SDRAM_nRAS, SDRAM_nCS} = 'Z;
assign USER_OUT = '1;

assign DDRAM_CLK = clk_sys;
assign CE_PIXEL  = ce_pix;

assign VGA_SL = 0;
assign VGA_F1 = field;
assign VGA_SCALER= 0;
assign VGA_DISABLE = 0;

assign AUDIO_L = 0;
assign AUDIO_R = 0;
assign AUDIO_S = 1;
assign AUDIO_MIX = 0;
assign HDMI_FREEZE = 0;
assign HDMI_BLACKOUT = 0;
assign HDMI_BOB_DEINT = 0;

assign LED_DISK  = 0;
assign LED_POWER = 0;
assign LED_USER  = 0;
assign BUTTONS   = 0;

`include "build_id.v"
localparam CONF_STR = {
	"MMCCORE;;",
	"-;",
	// The player's settings, grouped as on its old Settings screen. Shared
	// with mediacenter.ini: core_link.c reads them from mc_ctl words 22-23 and
	// pushes its values back through status_in, so only the layout here can
	// change, never the status bits. "Pn,Title;" is an entry with an arrow
	// that opens page n; "PnO..." entries are on that page.
	// Numbers: 0, +1 ... then the negatives up to -1, so L (minus) from 0 gives -1.
	"P1,Language;",
	"P1O[3:1],Menu language,Italiano,English,Espanol,Francais,Deutsch,Japanese,Chinese,Portugues;",
	"P1O[6:4],Audio language,Default,Italian,English,French,German,Spanish,Japanese,Portuguese;",
	"P1O[10:7],Subtitles,Default,Off,Italian,English,French,German,Spanish,Japanese,Portuguese;",
	"O[16:11],Audio delay,0,+0.05s,+0.10s,+0.15s,+0.20s,+0.25s,+0.30s,+0.35s,+0.40s,+0.45s,+0.50s,+0.55s,+0.60s,+0.65s,+0.70s,+0.75s,+0.80s,+0.85s,+0.90s,+0.95s,+1.00s,-1.00s,-0.95s,-0.90s,-0.85s,-0.80s,-0.75s,-0.70s,-0.65s,-0.60s,-0.55s,-0.50s,-0.45s,-0.40s,-0.35s,-0.30s,-0.25s,-0.20s,-0.15s,-0.10s,-0.05s;",
	"O[18],Interlaced,Off,On;",
	"O[19],Controller layout,Switch,Xbox;",
	"P2,CRT Adjust;",
	"P2O[24:20],Width,0,+1,+2,+3,+4,+5,+6,+7,+8,+9,+10,+11,+12,+13,+14,+15,-16,-15,-14,-13,-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1;",
	"P2O[30:25],Horiz. position,0,+1,+2,+3,+4,+5,+6,+7,+8,+9,+10,+11,+12,+13,+14,+15,+16,+17,+18,+19,+20,+21,+22,+23,+24,+25,+26,+27,+28,+29,+30,+31,-32,-31,-30,-29,-28,-27,-26,-25,-24,-23,-22,-21,-20,-19,-18,-17,-16,-15,-14,-13,-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1;",
	"P2O[35:31],Height,0,+1,+2,+3,+4,+5,+6,+7,+8,+9,+10,+11,+12,+13,+14,+15,-16,-15,-14,-13,-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1;",
	"P2O[40:36],Vert. position,0,+1,+2,+3,+4,+5,+6,+7,+8,+9,+10,+11,+12,+13,+14,+15,-16,-15,-14,-13,-12,-11,-10,-9,-8,-7,-6,-5,-4,-3,-2,-1;",
	"P2-;",
	"P2O[49:47],15 kHz mode,Auto,576i PAL,288p PAL,480i NTSC,240p NTSC;",
	"P2O[46:45],Flicker filter,Auto,Off,On;",
	"P2O[52:50],Format,Auto,Full,4:3,16:9,2.35:1,1.85:1;",
	"P2O[53],Pan & scan,Off,On;",
	"P2-;",
	"P2T[54],Reset size and position;",
	"-;",
	"O[55],Output,15 kHz,31 kHz (480p/576p);",
	"-;",
	"J1,A,B,X,Y,L,R,Select,Start,ZL,ZR;",
	"V,v",`BUILD_DATE
};

wire ini_scandoubler;
wire [127:0] status;
wire  [31:0] joystick_0;
wire  [10:0] ps2_key;

// the player's values back into the Home menu (mc_ctl words 12-14)
wire  [63:0] st_in;
wire  [31:0] st_cnt;
reg   [31:0] st_cnt_old = 0;
reg          st_set = 0;
always @(posedge clk_sys) begin
	st_cnt_old <= st_cnt;
	st_set <= st_cnt != st_cnt_old;
end

hps_io #(.CONF_STR(CONF_STR)) hps_io
(
	.clk_sys(clk_sys),
	.HPS_BUS(HPS_BUS),
	.forced_scandoubler(ini_scandoubler),
	.joystick_0(joystick_0),
	.ps2_key(ps2_key),
	.status(status),
	.status_in({64'd0, st_in[63:1], 1'b0}),
	.status_set(st_set)
);

// 31 kHz (480p/576p) from MiSTer.ini (forced_scandoubler=1) or from the Home
// menu's Output option: on the analog port and on HDMI alike
wire forced_scandoubler = ini_scandoubler | status[55];

////////////////////   CLOCKS   ///////////////////
wire locked, clk_sys;
pll pll
(
	.refclk(CLK_50M),
	.rst(0),
	.outclk_0(clk_sys),
	.outclk_1(CLK_VIDEO),
	.locked(locked)
);

// the accelerator's own clock (mc_acc), as in the menu core (FPGA_CLK3_50,
// placed at FRACTIONALPLL_X0_Y56, away from pll_hdmi)
wire clk_acc, clk_par;
pll_acc pll_acc
(
	.refclk(CLK_50M_2),
	.rst(0),
	.outclk_0(clk_acc),
	.outclk_1(clk_par),
	.locked()
);

/////////////////////   DDR   ///////////////////
// mc_out (the 15 kHz output) shares the DDR port with mc_ctl (the control
// block), mc_zc (zero-copy) and mc_acc (the accelerator), mc_out first. No
// clearing master here: the bus is always theirs.

wire [28:0] fb_addr, ctl_addr, zc_addr, acc_addr, bus_addr;
wire  [7:0] fb_burst, ctl_burst, zc_burst, acc_burst, bus_burst;
wire [63:0] ctl_din, zc_din, acc_din, bus_din;
wire        fb_rd, fb_idle, bus_idle;
wire        ctl_rd, ctl_we, ctl_want, ctl_idle, ctl_grant, ctl_ready;
wire        zc_rd, zc_we, zc_want, zc_idle, zc_grant, zc_ready;
wire        acc_rd, acc_we, acc_want, acc_idle, acc_grant, acc_ready;
wire        fb_grant, fb_ready, bus_rd, bus_we;

// The Main resets the core (RESET, sysmem's reset_out) around loading it.
// While that lasts, f2sdram_safe_terminator (sys) passes no new request on
// but still lets it look taken: a read lost there never answers, and the
// watchdogs of mc_zc and mc_acc turned them off for good (the picture was
// on at once, from the control block left in memory). So no read goes out
// from a clock after RESET rises (the terminator sees it two clocks late)
// until 256 clocks after it falls: the bus looks busy, the read waits, and
// no master starts a transfer (own low). A write burst under way goes on.
reg       rst_s = 1, rst_s2 = 1;
reg [7:0] rst_cnt = 8'hFF;
reg [6:0] rst_seen = 0;
always @(posedge clk_sys) begin
	rst_s  <= RESET;
	rst_s2 <= rst_s;
	if (rst_s) rst_cnt <= 8'hFF;
	else if (rst_cnt) rst_cnt <= rst_cnt - 1'd1;
	if (rst_s && !rst_s2 && ~&rst_seen) rst_seen <= rst_seen + 1'd1;
end
wire ddr_hold = rst_s || rst_cnt != 0;
wire ddr_busy = DDRAM_BUSY || (ddr_hold && bus_rd);

/////////////////////   PICTURE SETTINGS (control block)   ///////////////////

wire        FB, WIDE, PILLAR, CROP, FIELDS, VFILTER, MENU_PAL;
wire  [9:0] RATIO;
wire  [2:0] CRT_MODE;
wire signed [4:0] ADJ_HSIZE, ADJ_VSIZE, ADJ_VPOS;
wire signed [5:0] ADJ_HPOS;

wire  [5:0] fbc_fmt;
wire [31:0] fbc_base;
wire [11:0] fbc_width, fbc_height, fbc_arx, fbc_ary;

reg         PAL = 0, ILACE = 0, SCALED = 0; // set by the video timing below
reg   [3:0] out_mode;

// Home menu "Reset CRT adjust": the Main pulses status[54] for a moment, too
// short for a poll; each press toggles a bit instead (mc_ctl word 20 [4]).
reg          osd_req = 0, osd_old = 0;
always @(posedge clk_sys) begin
	osd_old <= status[54];
	osd_req <= osd_req ^ (status[54] & ~osd_old);
end
wire [13:0] fbc_stride;


// Bus counters for diagnosis, read by the player in the control block
// (words 24-27): mc_zc and mc_acc never answered on MMC_Core.
reg [31:0] dbg_zwant = 0, dbg_zxfer = 0, dbg_awant = 0;
reg [23:0] dbg_axfer = 0;
always @(posedge clk_sys) begin
	if (zc_want) dbg_zwant <= dbg_zwant + 1'd1;
	if ((zc_rd || zc_we) && zc_grant && !ddr_busy) dbg_zxfer <= dbg_zxfer + 1'd1;
	if (acc_want) dbg_awant <= dbg_awant + 1'd1;
	if ((acc_rd || acc_we) && acc_grant && !ddr_busy) dbg_axfer <= dbg_axfer + 1'd1;
end
// Words asked minus words received, for each master (words 28-31): a
// few in flight at most when all is well; growing for one master and
// falling for another: words given to the wrong one; growing alone: words
// the memory never sent.
wire [1:0] bus_who;
reg [31:0] lost_m = 0, lost_c = 0, lost_z = 0, lost_a = 0;
wire [31:0] lost_d = ((DDRAM_RD && !DDRAM_BUSY) ? {24'd0, DDRAM_BURSTCNT} : 32'd0) - {31'd0, DDRAM_DOUT_READY};
always @(posedge clk_sys)
	case (bus_who)
		0: lost_m <= lost_m + lost_d;
		1: lost_c <= lost_c + lost_d;
		2: lost_z <= lost_z + lost_d;
		3: lost_a <= lost_a + lost_d;
	endcase
// Those stayed 0 (every word comes, to the right master), so words 28-31
// give instead the longest wait for words (clocks of 108 MHz): a stretch
// with words asked for, not all received, and none arriving.
wire [31:0] lost_who = bus_who == 0 ? lost_m : bus_who == 1 ? lost_c : bus_who == 2 ? lost_z : lost_a;
reg  [31:0] wait_cur = 0, wait_m = 0, wait_c = 0, wait_z = 0, wait_a = 0;
always @(posedge clk_sys) begin
	wait_cur <= (lost_who != 0 && !DDRAM_DOUT_READY) ? wait_cur + 1'd1 : 32'd0;
	case (bus_who)
		0: if (wait_cur > wait_m) wait_m <= wait_cur;
		1: if (wait_cur > wait_c) wait_c <= wait_cur;
		2: if (wait_cur > wait_z) wait_z <= wait_cur;
		3: if (wait_cur > wait_a) wait_a <= wait_cur;
	endcase
end
wire [255:0] ctl_dbg = {wait_c, wait_m, wait_a, wait_z,
                        FB, rst_seen, dbg_axfer, dbg_awant, dbg_zxfer, dbg_zwant};

mc_ctl mc_ctl
(
	.clk(clk_sys),
	.ddr_addr(ctl_addr),
	.ddr_burst(ctl_burst),
	.ddr_rd(ctl_rd),
	.ddr_we(ctl_we),
	.ddr_din(ctl_din),
	.ddr_busy(ddr_busy),
	.ddr_dout(DDRAM_DOUT),
	.ddr_dout_ready(ctl_ready),
	.grant(ctl_grant),
	.want(ctl_want),
	.idle(ctl_idle),

	.joy(joystick_0),
	.ps2_key(ps2_key),
	.mode(out_mode),
	.osd(osd_req),
	.status(status[63:0]),
	.dbg(ctl_dbg),
	.st_in(st_in),
	.st_cnt(st_cnt),

	.on(FB),
	.fields(FIELDS),
	.wide(WIDE),
	.pillar(PILLAR),
	.crop(CROP),
	.vfilter(VFILTER),
	.crt_mode(CRT_MODE),
	.menu_pal(MENU_PAL),
	.ratio(RATIO),
	.fmt(fbc_fmt),
	.base(fbc_base),
	.width(fbc_width),
	.height(fbc_height),
	.stride(fbc_stride),
	.arx(fbc_arx),
	.ary(fbc_ary),
	.adj_hsize(ADJ_HSIZE),
	.adj_hpos(ADJ_HPOS),
	.adj_vsize(ADJ_VSIZE),
	.adj_vpos(ADJ_VPOS)
);

/////////////////////   HDMI: the core's frame buffer   ///////////////////

`ifdef MISTER_FB
assign FB_EN          = FB;
assign FB_FORMAT      = fbc_fmt;
assign FB_WIDTH       = fbc_width;
assign FB_HEIGHT      = fbc_height;
assign FB_BASE        = fbc_base;
assign FB_STRIDE      = fbc_stride;
assign FB_FORCE_BLANK = 0;
`endif
assign VIDEO_ARX      = {1'b0, fbc_arx};
assign VIDEO_ARY      = {1'b0, fbc_ary};

mc_zc mc_zc
(
	.clk(clk_sys),
	.enable(FB),
	.ddr_addr(zc_addr),
	.ddr_burst(zc_burst),
	.ddr_rd(zc_rd),
	.ddr_we(zc_we),
	.ddr_din(zc_din),
	.ddr_busy(ddr_busy),
	.ddr_dout(DDRAM_DOUT),
	.ddr_dout_ready(zc_ready),
	.grant(zc_grant),
	.want(zc_want),
	.idle(zc_idle)
);

mc_acc mc_acc
(
	.clk(clk_acc),
	.clk_par(clk_par),
	.clk_bus(clk_sys),
	.enable(FB),
	.ddr_addr(acc_addr),
	.ddr_burst(acc_burst),
	.ddr_rd(acc_rd),
	.ddr_we(acc_we),
	.ddr_din(acc_din),
	.ddr_busy(ddr_busy),
	.ddr_dout(DDRAM_DOUT),
	.ddr_dout_ready(acc_ready),
	.grant(acc_grant & FB),
	.want(acc_want),
	.idle(acc_idle)
);

mc_bus4 mc_bus
(
	.clk(clk_sys),
	.own(!ddr_hold),
	.m_addr(fb_addr),
	.m_burst(fb_burst),
	.m_rd(fb_rd),
	.m_idle(fb_idle),
	.m_grant(fb_grant),
	.m_ready(fb_ready),
	.c_addr(ctl_addr),
	.c_burst(ctl_burst),
	.c_rd(ctl_rd),
	.c_we(ctl_we),
	.c_din(ctl_din),
	.c_want(ctl_want),
	.c_idle(ctl_idle),
	.c_grant(ctl_grant),
	.c_ready(ctl_ready),
	.z_addr(zc_addr),
	.z_burst(zc_burst),
	.z_rd(zc_rd),
	.z_we(zc_we),
	.z_din(zc_din),
	.z_want(zc_want),
	.z_idle(zc_idle),
	.z_grant(zc_grant),
	.z_ready(zc_ready),
	.a_addr(acc_addr),
	.a_burst(acc_burst),
	.a_rd(acc_rd),
	.a_we(acc_we),
	.a_din(acc_din),
	.a_want(acc_want & FB),
	.a_idle(acc_idle),
	.a_grant(acc_grant),
	.a_ready(acc_ready),
	.busy(ddr_busy),
	.ready(DDRAM_DOUT_READY),
	.addr(bus_addr),
	.burst(bus_burst),
	.rd(bus_rd),
	.we(bus_we),
	.din(bus_din),
	.idle(bus_idle),
	.who(bus_who)
);

assign DDRAM_ADDR     = bus_addr;
assign DDRAM_BURSTCNT = bus_burst;
assign DDRAM_RD       = bus_rd & ~ddr_hold;
assign DDRAM_WE       = bus_we;
assign DDRAM_BE       = 8'hFF;
assign DDRAM_DIN      = bus_din;

/////////////////////   VIDEO (15 kHz output)   ///////////////////
// The menu core's video timing and mc_out, unchanged (see menu.sv).

localparam lfsr_n = 63;

// the 15 kHz mode really produced, for the player (control block word 20)
always @(posedge clk_sys) out_mode <= {forced_scandoubler, SCALED, ILACE, PAL};

wire fb_ok = FB && (fbc_fmt[2:0] == 3'b110 || (fbc_fmt[5] && fbc_fmt[2:0] == 3'b100)) && fbc_width && fbc_height;
wire force_mode = fb_ok && !forced_scandoubler && CRT_MODE >= 3'd1 && CRT_MODE <= 3'd4;
wire std_pal = (fbc_height == 576 || fbc_height == 288) ? 1'b1 :
               (fbc_height == 480 || fbc_height == 240) ? 1'b0 : MENU_PAL;
wire next_pal = force_mode ? (CRT_MODE <= 3'd2) : fb_ok ? std_pal : MENU_PAL;
wire [11:0] next_lines = next_pal ? (forced_scandoubler ? 12'd576 : 12'd288) : (forced_scandoubler ? 12'd480 : 12'd240);
wire next_scaled = fb_ok && (force_mode || fbc_width > 720 || fbc_height > next_lines);
wire next_ilace = force_mode ? (CRT_MODE == 3'd1 || CRT_MODE == 3'd3)
                             : next_scaled && !forced_scandoubler && fbc_height >= 400;

reg   [9:0] hc;
reg   [9:0] vc;
reg   [9:0] vvc;
reg         field = 0;

reg  [lfsr_n:0] rnd_reg;
wire [lfsr_n:0] rnd;

wire  [5:0] rnd_c = {rnd_reg[0],rnd_reg[1],rnd_reg[2],rnd_reg[2],rnd_reg[2],rnd_reg[2]};

lfsr #(lfsr_n) random(rnd);

wire [9:0] last_line = PAL ? (forced_scandoubler ? 10'd623 : (ILACE & ~field) ? 10'd312 : 10'd311)
                           : (forced_scandoubler ? 10'd523 : (ILACE & ~field) ? 10'd262 : 10'd261);
wire [9:0] last_pix  = PAL ? 10'd863 : 10'd857;
wire [9:0] hs_start  = PAL ? 10'd732 : 10'd736;

reg ce_pix;
always @(posedge CLK_VIDEO) begin
	if(forced_scandoubler) ce_pix <= 1;
		else ce_pix <= ~ce_pix;

	if(ce_pix) begin
		if(hc == last_pix) begin
			hc <= 0;
			if(vc == last_line) begin
				vc <= 0;
				vvc <= vvc + 9'd6;
				if(!ILACE || field) begin
					PAL    <= next_pal;
					ILACE  <= next_ilace;
					SCALED <= next_scaled;
					field  <= 0;
				end
				else field <= 1;
			end else begin
				vc <= vc + 1'd1;
			end
		end else begin
			hc <= hc + 1'd1;
		end

		rnd_reg <= rnd;
	end
end

reg HBlank;
reg HSync;
reg VBlank;
reg VSync;

wire [9:0] vs_hc = (ILACE & field) ? (PAL ? 10'd300 : 10'd307) : hs_start;

always @(posedge CLK_VIDEO) begin
	if (hc == 720) HBlank <= 1;
		else if (hc == 0) HBlank <= 0;

	if (hc == vs_hc) begin
		if(PAL) begin
			if(vc == (forced_scandoubler ? 582 : 291)) VSync <= 1;
				else if (vc == (forced_scandoubler ? 588 : 294)) VSync <= 0;
		end
		else begin
			if(vc == (forced_scandoubler ? 486 : 243)) VSync <= 1;
				else if (vc == (forced_scandoubler ? 492 : 246)) VSync <= 0;
		end
	end

	if (hc == hs_start) begin
		HSync <= 1;
		if(PAL) begin
			if(vc == (forced_scandoubler ? 575 : 287)) VBlank <= 1;
				else if (vc == last_line) VBlank <= 0;
		end
		else begin
			if(vc == (forced_scandoubler ? 479 : 239)) VBlank <= 1;
				else if (vc == last_line) VBlank <= 0;
		end
	end

	if (hc == hs_start + 10'd64) HSync <= 0;
end

reg  [7:0] cos_out;
wire [5:0] cos_g = cos_out[7:3]+6'd32;
cos cos(vvc + {vc>>forced_scandoubler, 2'b00}, cos_out);

wire [7:0] comp_v = (cos_g >= rnd_c) ? {cos_g - rnd_c, 2'b00} : 8'd0;

wire [23:0] fb_rgb;
wire        fb_active;

mc_out mc_out
(
	.clk_sys(clk_sys),
	.ddr_grant(fb_grant),
	.ddr_addr(fb_addr),
	.ddr_burst(fb_burst),
	.ddr_rd(fb_rd),
	.ddr_busy(ddr_busy),
	.ddr_dout(DDRAM_DOUT),
	.ddr_dout_ready(fb_ready),
	.ddr_idle(fb_idle),

	.fb_fmt(fbc_fmt),
	.fb_base(fbc_base),
	.fb_width(fbc_width),
	.fb_height(fbc_height),
	.fb_stride(fbc_stride),

	.clk_vid(CLK_VIDEO),
	.ce_pix(ce_pix),
	.show(FB),
	.scaled(SCALED),
	.wide(WIDE),
	.ratio(RATIO),
	.pillar(PILLAR),
	.crop(CROP),
	.ilace(ILACE),
	.fields(FIELDS),
	.vfilter(VFILTER),
	.adj_hsize(ADJ_HSIZE),
	.adj_hpos(ADJ_HPOS),
	.adj_vsize(ADJ_VSIZE),
	.adj_vpos(ADJ_VPOS),
	.field(field),
	.hc(hc),
	.vc(vc),
	.height(PAL ? (forced_scandoubler ? 10'd576 : 10'd288) : (forced_scandoubler ? 10'd480 : 10'd240)),
	.rgb(fb_rgb),
	.active(fb_active)
);

reg [2:0] sync;
always @(posedge CLK_VIDEO) sync <= {~(HBlank | VBlank), HSync, VSync};

assign VGA_DE  = sync[2];
assign VGA_HS  = sync[1];
assign VGA_VS  = sync[0];
assign VGA_R   = fb_active ? fb_rgb[23:16] : comp_v;
assign VGA_G   = fb_active ? fb_rgb[15:8]  : comp_v;
assign VGA_B   = fb_active ? fb_rgb[7:0]   : comp_v;

endmodule

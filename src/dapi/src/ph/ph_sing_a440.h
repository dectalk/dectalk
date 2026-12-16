/*
 * ph_sing_a440.h - exact A = 440 singing and smooth glides for US English (DT499_SING).
 * Included from ph_drwt01.c.
 *
 * Sung notes (phoneme<duration,1..37>) are tuned to exact equal temperament with A4 (note 34) = 440 Hz,
 * C2 to C5. DECtalk's note table was written for A = 430.4 and the old "frac4mul(f0, 4190)" moved it
 * up by about 40 cents; the result was close to A = 440 but never exact, and the period went to the
 * vocal tract in whole quarter samples, so every note was a few cents sharp or flat.
 *
 * Here the pitch period goes to the vocal tract exactly: OUT_T0 carries whole quarter samples
 * (at 10 kHz, as before) and OUT_SF the remaining sixteenths of a quarter sample; the vocal tract
 * carries the remainder from period to period. On top of that, each held note is scaled by a small
 * per-note factor (sing_cal_*) measured from this engine's own periods, so its time-averaged pitch,
 * vibrato included, is exactly A = 440 equal temperament (within about 0.02 cents).
 *
 * Glides (the 100 ms move to a new note, and Hz targets phoneme<duration,Hz>) send the exact period
 * every frame with a "slide" flag, and the vocal tract moves the period pulse by pulse inside the
 * frame, so a glide is a smooth slide instead of a staircase. Hz targets are sung as written (a glide
 * to 512 Hz stops at 512).
 *
 * Speech is not affected: outside singing OUT_SF is 0 and the period is sent as before.
 */

#ifndef OUT_SF
#define OUT_SF 20	/* spare voice-block word (OUT_FNP is used only with NEW_VTM): pitch-period fraction */
#endif

/* per-instance state is in DPH_T (ph_data.h): sing_vib, sing_base, sing_note, sing_resid */

/* Exact equal temperament, Hz x 100, notes 1-37 (C2-C5): A4 (note 34) = 440 Hz */
static const S32 sing_et[37] = {
	6541, 6930, 7342, 7778, 8241, 8731, 9250, 9800, 10383, 11000, 11654, 12347,
	13081, 13859, 14683, 15556, 16481, 17461, 18500, 19600, 20765, 22000, 23308, 24694,
	26163, 27718, 29366, 31113, 32963, 34923, 36999, 39200, 41530, 44000, 46616, 49388,
	52325 };

/* Per-note period scale (Q16, 65536 = unchanged) so each held note averages exactly A = 440,
 * vibrato included; measured from this engine (see src/docs/DT499.md, "Singing"). */
#include "ph_sing_cal.h"
#if PC_SAMPLE_RATE == 10000
#define SING_CAL sing_cal_10
#else
#define SING_CAL sing_cal_11
#endif

extern short notetab[];

/* engine pitch (Hz*10, before the 4190 scale) -> exact Hz*100: each note's notetab value lands on its
 * exact frequency, and anything in between (glides, vibrato) is interpolated, so it stays smooth */
static S32 sing_map (S32 u)
{
	int i = 0;
	if (u <= notetab[0]) i = 0;
	else if (u >= notetab[35]) i = 35;
	else while (i < 35 && u >= notetab[i + 1]) i++;
	return sing_et[i] + ((u - notetab[i]) * (sing_et[i + 1] - sing_et[i])) / (notetab[i + 1] - notetab[i]);
}

/* the per-note calibration: on a held note that note's factor; during a glide between notes it is
 * interpolated by pitch, so it joins both notes smoothly; a glide in Hz is left exact */
static S32 sing_cal_apply (PDPH_T pDph_t, S32 fine)
{
	PDPHSETTAR_ST pDphsettar = pDph_t->pSTphsettar;
	S32 c, v;
	if (pDphsettar->vibsw != 1 || pDph_t->f0mode != SINGING) return fine;
	if (pDphsettar->delnote == 0) c = SING_CAL[pDph_t->sing_note];
	else
	{
		S32 f = pDph_t->f0prime, a, b; int k = 0;
		while (k < 35 && f >= frac4mul (notetab[k + 1], 4190)) k++;
		a = frac4mul (notetab[k], 4190); b = frac4mul (notetab[k + 1], 4190);
		if (f <= a) c = SING_CAL[k];
		else if (f >= b) c = SING_CAL[k + 1];
		else c = SING_CAL[k] + (S32) (((long long) (f - a) * (SING_CAL[k + 1] - SING_CAL[k])) / (b - a));
	}
	v = (S32) (((long long) fine * c) + pDph_t->sing_resid);
	pDph_t->sing_resid = v & 0xffff;
	return v >> 16;
}

#ifdef SINGDBG
#include <stdio.h>
#define SING_LOG(f) fprintf (stderr, "SF %d %ld %d %d %d\n", pDph_t->sing_note, (long) (f), pDph_t->f0prime, pDphsettar->vibsw, pDphsettar->delnote)
#else
#define SING_LOG(f)
#endif

/* temp = period in quarter samples at 10 kHz, as before. While singing, the period goes out exactly:
 * returns whole quarter samples and puts the sixteenths of one in OUT_SF (0x100 = sung frame,
 * 0x200 = slide the period through this frame). Speech is sent as before (OUT_SF = 0). */
static short sing_t0 (PDPH_T pDph_t, short temp)
{
	PDPHSETTAR_ST pDphsettar = pDph_t->pSTphsettar;
	S32 fv, fine, u, f100;
	if (pDph_t->f0mode < SINGING || pDph_t->f0prime <= 0)	/* sung notes, Hz targets and timed targets */
	{
		pDph_t->parstochip[OUT_SF] = 0;
		pDph_t->sing_vib = 0;
		return temp;
	}
	fv = pDph_t->sing_base + frac4mul (pDph_t->sing_vib, 4190);	/* vibrato around the note, also above the f0 ceiling (C5) */
	/* undo the 4190 scale; notes go to exact equal temperament, Hz targets are sung as written */
	u = (pDph_t->f0mode == SINGING) ? (fv * 4096L + 2095) / 4190 : fv;
	f100 = (pDphsettar->vibsw == 1) ? sing_map (u) : u * 10;
	if (f100 < 4000) f100 = 4000;
	fine = (64000000L + f100 / 2) / f100;	/* sixteenths of a quarter sample at 10 kHz */
	fine = sing_cal_apply (pDph_t, fine);
	SING_LOG (fine);
	pDph_t->parstochip[OUT_SF] = (short) (((pDphsettar->delnote != 0) ? 0x300 : 0x100) | (fine & 15));
	pDph_t->sing_vib = 0;
	return (short) (fine >> 4);
}

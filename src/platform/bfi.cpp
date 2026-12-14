/* Templar: No Misgivings
 *
 * Black frame insertion: fitting a 60 Hz strobe to the display, pacing, and
 * the brightness boost. See bfi.h.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "platform/bfi.h"

#include <math.h>

namespace Templar {

BfiPlan bfiPlan(float refreshHz) {
	BfiPlan p;
	p.refreshHz = refreshHz;
	if (!(refreshHz > 1.0f)) {
		p.problem = kBfiUnknownRate;
		return p;
	}
	if (refreshHz < 2 * kBfiStrobeHz * 0.995f) {
		p.problem = kBfiTooSlow;
		return p;
	}
	const int n = (int)floorf(refreshHz / kBfiStrobeHz + 0.5f);
	const float off = fabsf(refreshHz - (float)(n * kBfiStrobeHz));
	if (n % 2 != 0 || n > kBfiMaxRefreshes || off > refreshHz * 0.005f) {
		p.problem = kBfiNotMultiple;
		return p;
	}
	p.problem = kBfiOk;
	p.refreshesPerStrobe = n;
	p.litRefreshes = n / 2;
	return p;
}

void BfiPacer::reset(const BfiPlan &plan) {
	_plan = plan;
	_phase = 0;
	_haveLast = false;
	_lastUs = 0;
	_missed = 0;
	_strobes = 0;
	_early = 0;
}

int BfiPacer::presented(uint64_t nowUs) {
	const int n = _plan.refreshesPerStrobe;
	if (_phase == 0)
		_strobes++;
	int took = 1;
	if (_haveLast && n > 0 && _plan.refreshHz > 0.0f) {
		const double period = 1e6 / _plan.refreshHz;
		const double dt = (double)(nowUs - _lastUs);
		// Under a third of a refresh: this present didn't wait for the display.
		_early = dt < period / 3 ? _early + 1 : 0;
		took = (int)floor(dt / period + 0.5);
		if (took < 1)
			took = 1;
		if (took > n)
			took = n;
	}
	_haveLast = true;
	_lastUs = nowUs;
	_missed += took - 1;
	if (n <= 0)
		return took;
	const bool wasLit = _phase < _plan.litRefreshes;
	_phase += took;
	if (_phase >= n) {
		// A late lit present must not swallow the whole black half: show at
		// least one black refresh before the next strobe. Late black
		// presents just start the next strobe.
		_phase = wasLit ? _plan.litRefreshes : 0;
	}
	return took;
}

void bfiBoostTable(uint8_t table[256]) {
	for (int i = 0; i < 256; i++) {
		const double x = pow(i / 255.0, 2.2);
		const double y = 2.0 * x - x * x;
		int v = (int)floor(pow(y, 1.0 / 2.2) * 255.0 + 0.5);
		table[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
	}
}

static int roundHz(float hz) {
	return (int)floorf(hz + 0.5f);
}

int refreshRateChoices(const float *rates, int count, int *out, int maxOut) {
	int n = 0;
	for (int i = 0; i < count; i++) {
		const int hz = roundHz(rates[i]);
		if (hz <= 0)
			continue;
		bool seen = false;
		for (int j = 0; j < n; j++)
			if (out[j] == hz)
				seen = true;
		if (seen || n >= maxOut)
			continue;
		int k = n++;
		while (k > 0 && out[k - 1] > hz) {
			out[k] = out[k - 1];
			k--;
		}
		out[k] = hz;
	}
	return n;
}

int pickRefreshRate(const float *rates, int count, int wantHz) {
	int best = -1;
	for (int i = 0; i < count; i++) {
		if (wantHz <= 0 || roundHz(rates[i]) != wantHz)
			continue;
		if (best < 0 || fabsf(rates[i] - wantHz) < fabsf(rates[best] - wantHz))
			best = i;
	}
	return best;
}

int pickBfiRefreshRate(const float *rates, int count) {
	int best = -1;
	for (int i = 0; i < count; i++)
		if (bfiPlan(rates[i]).ok() && (best < 0 || rates[i] < rates[best]))
			best = i;
	return best;
}

} // End of namespace Templar

"""Host test of production C routines with a reference DFT and a fake Si5351."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1] / 'Src/analyzer'
dsp = (root / 'dsp/dsp.c').read_text()
gen = (root / 'gen/gen.c').read_text()


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start)+2] + '\n'


code = r'''
#include <assert.h>
#include <math.h>
#include <complex.h>
#define I2S_AUDIOFREQ_48K 48000
typedef int arm_rfft_fast_instance_f32;
static void arm_rfft_fast_init_f32(int *s, int n) { *s = n; }
static void arm_rfft_fast_f32(int *n, float *x, float *y, int inverse) {
    for (int k=1; k<*n/2; k++) {
        double complex z=0;
        for (int i=0; i<*n; i++)
            z += x[i]*cexp(-2*M_PI*I*k*i/(*n));
        y[2*k]=creal(z);
        y[2*k+1]=cimag(z);
    }
}
void DSP_Sample(void) {}
static unsigned tx, lo;
static void off(void) { tx=lo=0; }
static void tune(unsigned f) { lo=f; }
static void GEN_SetMeasurementFreq(unsigned f) { tx=f; }
static struct { void (*Off)(void); void (*SetLO)(unsigned); } gen = {off,tune};
enum {CFG_PARAM_SYNTH_TYPE, CFG_PARAM_SI5351_MAX_FREQ, CFG_SYNTH_SI5351};
static unsigned CFG_GetParam(unsigned key) { return key ? 160000000 : CFG_SYNTH_SI5351; }
'''
code += dsp[dsp.index('float windowfunc['):dsp.index('int16_t audioBuf[')].strip()+'\n'
code += 'int16_t audioBuf[(NSAMPLES + NDUMMY)*2];\n'
code += function(dsp, 'static float complex DSP_FFT(int channel)')
code += function(dsp, 'void DSP_DiagnosticNoise(')
code += function(dsp, 'uint32_t DSP_GetIF(void)')
code += function(gen, 'unsigned GEN_TuneDiagnostic(')
code += r'''
int main(void) {
    DSP_Noise d[2];
    DSP_DiagnosticNoise(d);
    assert(d[0].rms==0 && d[1].peakHz==0);
    int ns=NSAMPLES-1;
    for (int i=0; i<NSAMPLES; i++) {
        WINDOW
        double phase = 2*M_PI*i/NSAMPLES;
        audioBuf[NDUMMY+2*i] = lround(500 + 1000*sin(8*phase));
        audioBuf[NDUMMY+2*i+1] = lround(-200 + 2000*cos(FFTBIN*phase));
    }
    DSP_DiagnosticNoise(d);
    assert(fabs(d[0].rms-707.107)<0.2 && fabs(d[1].rms-1414.214)<0.2);
    assert(d[0].peakHz==750 && d[1].peakHz==10031.25);
    assert(d[0].band<1 && d[1].band>1000);
    assert(fabs(d[0].peak-426)<1);
    unsigned freq[]={450000000,868000000,480000001};
    unsigned div[]={3,5,5};
    for (int i=0; i<3; i++) {
        assert(GEN_TuneDiagnostic(freq[i],1)==div[i] && tx==freq[i]);
        assert(GEN_TuneDiagnostic(freq[i],0)==div[i] && !tx);
        assert(lo==(freq[i]-10031)/div[i]);
    }
}
'''.replace('WINDOW', next(line for line in dsp.splitlines() if 'windowfunc[i] =' in line))

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'rf'
    (Path(tmp) / 'stm32746g_discovery_audio.h').touch()
    subprocess.run(['cc', '-I', tmp, '-include', root / 'dsp/dsp.h',
                    '-x', 'c', '-', '-o', exe, '-lm'], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
print('OK · RMS, FFT, IF, LO, 450/868 MHz and harmonic boundary')

#pragma once
struct Engine;
extern "C" {
Engine* engine_new(float gate);
void engine_free(Engine*);
void engine_add(Engine*, const float*, int n, float root);
void engine_set_vocoder(Engine*, int enabled);
int engine_frozen(const Engine*);
int engine_sustaining(const Engine*);
void engine_auto_gate(Engine*, int enabled);
float engine_threshold(const Engine*);
void engine_gate(Engine*, float);
void engine_rewind(Engine*);
#ifdef VOCO_SAMPLER
void engine_style(Engine*,int style);
void engine_articulation(const Engine*,int* style,int* root,int* end);
void engine_timing(const Engine*,int* picks,int* heads,int* headMs,int* vowelMs,int* carried);
#endif
int engine_process(Engine*,const float*,float*,int,float*);
}

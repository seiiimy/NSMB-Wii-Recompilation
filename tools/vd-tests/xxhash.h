struct XXH3_state_t {};
inline XXH3_state_t* XXH3_createState(){return nullptr;}
inline void XXH3_64bits_reset(XXH3_state_t*){}
inline void XXH3_64bits_update(XXH3_state_t*,void*,size_t){}
inline uint64_t XXH3_64bits_digest(XXH3_state_t*){return 0;}
inline void XXH3_freeState(XXH3_state_t*){}

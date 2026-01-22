#include "cachesim.h"
#include<stdlib.h>
#include<string.h>

//Create a New Cache
cache_t *cache_create(int s, int E, int delay, cache_t *nextlevel) {

	//Create The New Cache
        cache_t *Cache = (cache_t *) malloc(sizeof(cache_t));

	//Find How Many Sets Are in The New Cache
	int S = (1 << s);

	//Find How Many Blocks Are in The New Cache Set Lines
	int B = (1 << LOGBSIZE);

	//Initialize Each Variable of The New Cache
	Cache -> cache_sets = (cacheset_t *) calloc(S, sizeof(cacheset_t)); //Allocate Memory For The Sets
  	Cache -> cache_next = nextlevel; //Next Level Down / NULL
  	Cache -> cache_E = E; //Number of Lines Per Set
  	Cache -> cache_s = s; //Log Base 2 of The Number of Sets (Number of Bits in Set Index)
  	Cache -> cache_delay = delay; //Unspecified Units

	//Loop Through Every Set in The New Cache
        cacheset_t *CurrentSet = Cache -> cache_sets;
	for (int i = 0; i < S; i++) {

		//Allocate The Lines of Each Set Within The New Cache
		CurrentSet -> lines = (cacheline_t *) calloc(E, sizeof(cacheline_t));

		//Loop Through Every Line in Every Set
                cacheline_t *CurrentLine = CurrentSet -> lines;
                for (int j = 0; j < E; j++) {

			//Initialize The Line's Valid + Dirty Bits to 0
                        CurrentLine -> valid = 0;
			CurrentLine -> dirty = 0;

			//Allocate The Blocks of Each Line Within The New Cache Set
			CurrentLine -> block = (uint8_t *) calloc(B, sizeof(uint8_t));

                        //Next Line to Initialize
                        CurrentLine++;
		}

		//Allocate UseInfo
		CurrentSet -> useinfo = (uint8_t *) malloc(E); //One Byte Per Line
		uint8_t *UseInfo = CurrentSet -> useinfo;
		for (int j = 0; j < E; j++) {
			UseInfo[j] = j;
		}

		//Next Set to Initialize
                CurrentSet++;
	}


	//Return The Created Cache
	return Cache;
}

//Access a Cache For Read/Write
int cache_access(cache_t *c, addr_t addr, void *value, int size, int iswrite) {

	//Get The Tag, Index, + Offset Sizes For The Cache
	int IndexSize = c -> cache_s;
	int OffsetSize = LOGBSIZE;
	int TagSize = sizeof(addr) * 8 - IndexSize - OffsetSize;

	//Use The Address to Get The Tag, Index, + Offset
	addr_t Tag = (addr >> (sizeof(addr) * 8 - TagSize));
	addr_t addr2 = addr - (Tag << (sizeof(addr) * 8 - TagSize));
	int Index = (addr2 >> (OffsetSize));
	int Offset = addr2 - (Index << OffsetSize);

	//Get an Integer of Delay From Cache/Memory
	int Delay = 0;
	int Found = 0;

	//Loop Through The Lines Within an Indexed Cache Set
	cacheline_t *IndexedSetLine = c -> cache_sets[Index].lines;
	int i = 0;
	while (Found == 0 && i < c -> cache_E) {

		//Check Whether The Line is Valid + The Tag is Right
		if (IndexedSetLine -> valid == 1 && IndexedSetLine -> tag == Tag) {
			//Value Retrieved
			Found = 1;
		}

		else {
			//Next Line to Check
			if (i != c -> cache_E - 1) {
                		IndexedSetLine++;
			}
			i++;
		}
	}

	if (i == c -> cache_E) {i--;}
	uint8_t *UseInfo = c -> cache_sets[Index].useinfo;

	cacheline_t *EvictedLine = IndexedSetLine;
	//Value is Not Found Within The Cache
	if (Found == 0) {

		//Line to be Evicted (Least Recently Used)
		int Evict = UseInfo[0];
		i = Evict;
		EvictedLine = &(c -> cache_sets[Index].lines[Evict]);

		//Check if Victim is Modified
		if (EvictedLine -> valid != 0 && EvictedLine -> dirty != 0) {
			//Get Address Using Tag + Index
                        addr_t Address = (EvictedLine -> tag << (c -> cache_s + LOGBSIZE)) + (Index << LOGBSIZE);

			//Write The Block to The Next Cache or Memory
			if (c -> cache_next == NULL) {
				//Access Memory For Write to a Lower Level
                        	Delay += mem_access(Address, EvictedLine -> block + Offset, 1 << OffsetSize, 1);
			}

			else {
				//Access a Lower Cache For Write to a Lower Level
                        	Delay += cache_access(c -> cache_next, Address, EvictedLine -> block + Offset, 1 << OffsetSize, 1);
			}
		}

		//Get Address Using Tag + Index
                addr_t Address2 = (Tag << (c -> cache_s + LOGBSIZE)) + (Index << LOGBSIZE);

		//Read The Block in From The Next Cache or Memory
		if (c -> cache_next == NULL) {
			//Access Memory For Read From a Lower Level up
			Delay += mem_access(Address2, EvictedLine -> block + Offset, 1 << OffsetSize, 0);
		}

		else {
			//Access a Lower Cache For Read From a Lower Level up
			Delay += cache_access(c -> cache_next, Address2, EvictedLine -> block + Offset, 1 << OffsetSize, 0);
		}

		//Set Valid/Dirty Bits to 1/0, Set Tag
		EvictedLine -> valid = 1;
        	EvictedLine -> tag = Tag;
		EvictedLine -> dirty = 0;
	}

	//Move Memory to Value From Block (up The Heirarchy)
	if (iswrite == 0) {
		memmove(value, EvictedLine -> block + Offset, size);
	}

	//Move Memory to Block From Value (Down The Heirarchy)
	else {
		memmove(EvictedLine -> block + Offset, value, size);
		EvictedLine -> dirty = 1;
	}

	//Update UseInfo
	int j;
	for (j = 0; j < c -> cache_E; j++) {
		if (UseInfo[j] == i) {break;}
	}
	for (; j + 1 < c -> cache_E; j++) {
		UseInfo[j] = UseInfo[j + 1];
	}
	UseInfo[c -> cache_E - 1] = i;

	//Delay of The Cache Access
	Delay += c -> cache_delay;

	return Delay;
}

//Flush a Cache
void cache_flush(cache_t *c) {

	//Get The Number of Sets in The Cache
	int S = (1 << c -> cache_s);

	//Loop Through Every Set in The Cache
	cacheset_t *CurrentSet = c -> cache_sets;
	for (int i = 0; i < S; i++) {

		//Loop Through Every Line in Every Set
		cacheline_t *CurrentLine = CurrentSet -> lines;
		for (int j = 0; j < c -> cache_E; j++) {

			//Get Address Using Tag + Index
			addr_t Address = (CurrentLine -> tag << (c -> cache_s + LOGBSIZE)) + (i << LOGBSIZE);

			//When Line is Dirty, Move Block Down
			if (CurrentLine -> dirty == 1) {
				cache_access(c -> cache_next, Address, CurrentLine -> block, 1 << LOGBSIZE, 1);
			}

			//Flush The Line by Setting The Line's Valid + Dirty Bits to 0
			CurrentLine -> valid = 0;
			CurrentLine -> dirty = 0;

			//Next Line to Flush
			CurrentLine++;
		}

		//Next Set to Flush
		CurrentSet++;
	}
}

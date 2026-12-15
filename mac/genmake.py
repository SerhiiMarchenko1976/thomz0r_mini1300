import re,os,glob,sys
src=open('Makefile').read()
head=src.split('INCLUDE =')[0].replace('-flto -MMD','-flto -MMD -fcommon').replace('-flto -TSrc','-fcommon -flto -TSrc')
defs=re.search(r'(DEFINE = .*?)\n\n',src,re.S).group(1)
ebp=open('F7Discovery.ebp',encoding='latin1').read()
units=[u.replace('\\','/') for u in re.findall(r'Unit filename="([^"]+\.(?:c|S|s))"',ebp)]
miss=[u for u in units if not os.path.exists(u)]
if miss: print('manquants',miss); units=[u for u in units if u not in miss]
c=[u for u in units if u.endswith('.c')]; S=[u for u in units if u.endswith('.S')]; s=[u for u in units if u.endswith('.s')]
incs=sorted({os.path.dirname(h) for h in glob.glob('Src/**/*.h',recursive=True) if not h.startswith('Src/net/lwip/') and not h.startswith('Src/mbedtls/')})+['Src/net/lwip/src/include','Src/mbedtls/include','Src/mbedtls']
rules=r'''
OBJS := $(SRC:%.c=obj/release/%.c.o)
OBJS += $(ASRC:%.S=obj/release/%.S.o)
OBJS += $(ASRC2:%.s=obj/release/%.s.o)
DEPS = $(OBJS:.o=.d)

all: bin/Release/F7Discovery.elf

bin/Release/F7Discovery.elf : $(OBJS)
	@mkdir -p bin/Release
	$(CC) $(OBJS) -o $@ $(LDFLAGS)
	$(OBJCOPY) -O binary $@ $@.bin
	$(SIZE) $@

obj/release/%.c.o : %.c
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) $(INCLUDE) $(DEFINE) -w -c $< -o $@

obj/release/%.S.o : %.S
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

obj/release/%.s.o : %.s
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -MMD -c $< -o $@

-include $(DEPS)
'''
open('Makefile.mac','w').write(head+'INCLUDE = '+' '.join('-I'+i for i in incs)+'\n\n'+defs+'\n\nSRC = '+' '.join(c)+'\nASRC = '+' '.join(S)+'\nASRC2 = '+' '.join(s)+'\n'+rules)
print('units',len(units))

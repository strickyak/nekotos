cd "$(dirname "$0")"

TARGET="$1"
shift
echo "TARGET=$TARGET"

# Command line arguments set configuration variables.
for x
do
    echo "$x"
done

DFLAGS=$(
    for x
    do
        echo " -D$x  "
        echo " -D$(echo $x | tr '=' '_')=1 "
    done
)

# All *.c files under /kernel/ are used.
KERNEL_CFILES=$(
    for x in $(cd kernel && echo [a-z]*.c)
    do
        echo "../kernel/$x"
    done
)

# And all the games.
GAMES=$(
    for x in games/[_a-z]*/game.c
    do
        NAME="$(basename $(dirname $x))"
        echo "$NAME.game"
    done
)

cat <<HERE

CFILES=$(echo ${KERNEL_CFILES})

GAMES=$(echo ${GAMES})

DFLAGS=$(echo ${DFLAGS})

HERE

# Slurp the common.mk file.
cat common.mk

for g in $GAMES
do
    x=$(basename $g .game)

    echo "$x.game: ../games/$x/game.c"
	echo '	python3 ../kernel/n1preprocess.py $<' $x.c $x.preload
    echo '	$(GCC) -fwhole-program -S $(GCFLAGS)' -I../games/$x -I.. -I../.. $x.c

	echo '	cat _kernel_sym.s >>' $x.s
	echo '	$(LWASM)' -o$x.o $x.s --list=$x.o.list --map=$x.o.map --symbol-dump=$x.o.sym
	echo '	$(LWLINK) --decb' --output=$x.post $x.o -lgcc --entry=__n1pre_entry --script=_game.script --map=$x.map
	echo '	cat' $x.preload $x.post \> $x.game
	echo '	grep "^Section:"' $x.map
	echo '	cp -vf' $x.game /tmp/$x.game
	echo '	cp -vf' $x.game /tmp/$x.'$$(cat _kernel.decb.hash).game'
	echo '	cp -vf' $x.game '$(NEKOTOS_OUT_DIR)'/$x.'$$(cat _kernel.decb.hash).game'
	echo '	cp -vf' $x.map '$(NEKOTOS_OUT_DIR)'/$x.'$$(cat _kernel.decb.hash).map'
	echo '	echo OKAY $@'
    echo

done

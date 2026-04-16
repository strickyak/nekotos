for x in *.png 
    do
            echo -n $x ...
            go run ../../tools/whatpmode/ $x  > _$x.tmp
            python3 decode.py _$x.tmp  _$x.h  _$x.bin
    done 

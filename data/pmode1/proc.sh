for x in *.png
do
    go run ../../tools/png2pmode1/png2pmode1.go -lang=C < $x > $x.h
done

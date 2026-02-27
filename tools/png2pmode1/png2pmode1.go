package main

import (
	"bufio"
	"bytes"
	"flag"
	"fmt"
	"image"
	_ "image/png"
	"log"
	"os"
	"strings"
)

var LANG = flag.String("lang", "", "empty for framebuffer binary, C or ASM for text")

var Targets = [][3]uint32{
	{0, 255, 0},   // Green
	{255, 255, 0}, // Yellow
	{0, 0, 255},   // Blue
	{255, 0, 0},   // Red
}

func MatchColor(r, g, b, a uint32) byte {
	near, neari := uint32(0xFFFFFFFF), 0
	for i, it := range Targets {
		d := (r-it[0])*(r-it[0]) + (g-it[1])*(g-it[1]) + (b-it[2])*(b-it[2])
		if d < near {
			near, neari = d, i
		}
	}
	return byte(neari)
}

func main() {
	flag.Parse()

	im, _, err := image.Decode(bufio.NewReader(os.Stdin))
	if err != nil {
		log.Panicf("Error on image on stdin: %v")
	}

	if im.Bounds().Min.X != 0 || im.Bounds().Min.Y != 0 {
		log.Panicf("bound min not 0,0")
	}

	if im.Bounds().Max.X != 128 || im.Bounds().Max.Y != 96 {
		log.Panicf("input image got %dx%d, wanted 128x96", im.Bounds().Max.X, im.Bounds().Max.Y)
	}

	var buf bytes.Buffer
	for y := 0; y < 96; y++ {
		for x := 0; x < 128; x += 4 {
			var z byte
			for b := 0; b < 4; b++ {
				c := MatchColor(im.At(x+b, y).RGBA())
				z |= c << (6 - b - b)
			}
			buf.WriteByte(z)
		}
	}
	bb := buf.Bytes()

	switch strings.ToUpper(*LANG) {
	case "":
		os.Stdout.Write(bb)
	case "C":
		for i := 0; i < len(bb); i += 8 {
			for j := 0; j < 8; j++ {
				fmt.Printf("0x%02x, ", bb[i+j])
			}
			fmt.Println()
		}
	case "ASM":
		for i := 0; i < len(bb); i += 8 {
			fmt.Print(" FCB ")
			for j := 0; j < 8; j++ {
				fmt.Printf("$%02x", bb[i+j])
				if j < 7 {
					fmt.Print(",")
				}
			}
			fmt.Println()
		}
	default:
		log.Panicf(`Bad --lang=%q ; expected "" or "C" or "ASM"`, *LANG)
	}
}

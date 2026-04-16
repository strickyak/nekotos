package main

/* Written by Gemini 3 Pro:  https://gemini.google.com/share/9f387cce63de */

import (
	"fmt"
	"image"
	"image/color"
	_ "image/png"
	"math"
	"os"
	"strings"
)

// CoCoColor represents a canonical MC6847 VDG color.
type CoCoColor struct {
	Name    string
	R, G, B uint32
}

var palette = []CoCoColor{
	{"Black", 0, 0, 0},
	{"Green", 0, 255, 0},
	{"Yellow", 255, 255, 0},
	{"Blue", 0, 0, 255},
	{"Red", 255, 0, 0},
	{"Buff", 255, 255, 255},
	{"Cyan", 0, 255, 255},
	{"Magenta", 255, 0, 255},
	{"Orange", 255, 128, 0},
}

// Color maps correlating VDG colors to their specific bit values
var colorMap4Normal = map[string]byte{"Green": 0, "Yellow": 1, "Blue": 2, "Red": 3}
var colorMap4Alt = map[string]byte{"Buff": 0, "Cyan": 1, "Magenta": 2, "Orange": 3}
var colorMap2Normal = map[string]byte{"Black": 0, "Green": 1}
var colorMap2Alt = map[string]byte{"Black": 0, "Buff": 1}

func colorDistance(r1, g1, b1, r2, g2, b2 uint32) float64 {
	dr := float64(r1) - float64(r2)
	dg := float64(g1) - float64(g2)
	db := float64(b1) - float64(b2)
	return math.Sqrt(dr*dr + dg*dg + db*db)
}

func getClosestColor(c color.Color) string {
	r, g, b, _ := c.RGBA()
	r >>= 8
	g >>= 8
	b >>= 8

	minDist := math.MaxFloat64
	bestColor := ""

	for _, pc := range palette {
		dist := colorDistance(r, g, b, pc.R, pc.G, pc.B)
		if dist < minDist {
			minDist = dist
			bestColor = pc.Name
		}
	}
	return bestColor
}

// compressRLE implements the custom Run-Length Encoding logic
func compressRLE(raw []byte) []byte {
	var comp []byte
	var rawBuf []byte

	// Helper to flush accumulated uncompressed bytes
	flushRaw := func() {
		for len(rawBuf) > 0 {
			chunkSize := len(rawBuf)
			if chunkSize > 127 {
				chunkSize = 127
			}
			comp = append(comp, byte(chunkSize))
			comp = append(comp, rawBuf[:chunkSize]...)
			rawBuf = rawBuf[chunkSize:]
		}
	}

	i := 0
	n := len(raw)
	for i < n {
		// Look ahead to count repeats of the current byte
		count := 1
		for i+count < n && raw[i+count] == raw[i] && count < 127 {
			count++
		}

		if count >= 3 {
			// We found a run of 3 or more. Flush any pending uncompressed data first.
			flushRaw()

			// Append repeat prefix (128 + count) and the byte value itself
			comp = append(comp, byte(128+count), raw[i])
			i += count
		} else {
			// Less than 3 repeats, treat as raw data
			rawBuf = append(rawBuf, raw[i])
			if len(rawBuf) == 127 {
				flushRaw() // Max chunk size reached, force flush
			}
			i++
		}
	}

	// Flush any remaining uncompressed data at the end of the image
	flushRaw()

	// Append the special terminating 0
	comp = append(comp, 0)

	return comp
}

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "Usage: cococheck <image.png>")
		os.Exit(1)
	}

	file, err := os.Open(os.Args[1])
	if err != nil {
		fmt.Fprintf(os.Stderr, "Invalid: Error opening file - %v\n", err)
		os.Exit(1)
	}
	defer file.Close()

	img, format, err := image.Decode(file)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Invalid: Could not decode image data\n")
		os.Exit(1)
	}
	if format != "png" {
		fmt.Fprintf(os.Stderr, "Invalid: Image must be a PNG file, found %s\n", format)
		os.Exit(1)
	}

	bounds := img.Bounds()
	w, h := bounds.Dx(), bounds.Dy()

	usedColors := make(map[string]bool)
	for y := bounds.Min.Y; y < bounds.Max.Y; y++ {
		for x := bounds.Min.X; x < bounds.Max.X; x++ {
			c := img.At(x, y)
			usedColors[getClosestColor(c)] = true
		}
	}

	isSubset := func(allowed []string) bool {
		for c := range usedColors {
			found := false
			for _, a := range allowed {
				if c == a {
					found = true
					break
				}
			}
			if !found {
				return false
			}
		}
		return true
	}

	colorSetNormal4 := []string{"Green", "Yellow", "Blue", "Red"}
	colorSetAlt4 := []string{"Buff", "Cyan", "Magenta", "Orange"}
	colorSetNormal2 := []string{"Black", "Green"}
	colorSetAlt2 := []string{"Black", "Buff"}

	modeStr := "Invalid"
	var pmodeNum, colorSetNum, hwWidth, hwHeight int
	var activeColorMap map[string]byte

	switch {
	case w == 128 && h == 96:
		hwWidth, hwHeight = 128, 96
		pmodeNum = 1
		if isSubset(colorSetNormal4) {
			modeStr, colorSetNum, activeColorMap = "PMODE1 Normal", 0, colorMap4Normal
		} else if isSubset(colorSetAlt4) {
			modeStr, colorSetNum, activeColorMap = "PMODE1 Alternate", 1, colorMap4Alt
		} else {
			modeStr = "Invalid: Colors are not a subset of a PMODE1 set"
		}

	case w == 256 && h == 192:
		hwHeight = 192
		if usedColors["Black"] {
			hwWidth = 256
			pmodeNum = 4
			if isSubset(colorSetNormal2) {
				modeStr, colorSetNum, activeColorMap = "PMODE4 Normal", 0, colorMap2Normal
			} else if isSubset(colorSetAlt2) {
				modeStr, colorSetNum, activeColorMap = "PMODE4 Alternate", 1, colorMap2Alt
			} else {
				modeStr = "Invalid: Colors are not a subset of a PMODE4 set"
			}
		} else {
			hwWidth = 128 // PMODE3 hardware width
			pmodeNum = 3
			if isSubset(colorSetNormal4) {
				modeStr, colorSetNum, activeColorMap = "PMODE3 Normal", 0, colorMap4Normal
			} else if isSubset(colorSetAlt4) {
				modeStr, colorSetNum, activeColorMap = "PMODE3 Alternate", 1, colorMap4Alt
			} else {
				modeStr = "Invalid: Colors are not a subset of a PMODE3 set"
			}
		}
	default:
		modeStr = fmt.Sprintf("Invalid: Dimensions %dx%d do not match expected PMODE resolutions", w, h)
	}

	if strings.HasPrefix(modeStr, "Invalid") {
		fmt.Fprintln(os.Stderr, modeStr)
		os.Exit(1)
	}

	// Generate Raw Framebuffer
	var rawFramebuffer []byte

	if pmodeNum == 1 || pmodeNum == 3 {
		// 4 Colors, 2 bits per pixel, 4 pixels per byte
		for y := 0; y < hwHeight; y++ {
			for x := 0; x < hwWidth; x += 4 {
				var b byte
				for i := 0; i < 4; i++ {
					pngX := x + i
					if pmodeNum == 3 {
						pngX *= 2
					}
					c := getClosestColor(img.At(pngX, y))
					bitVal := activeColorMap[c]
					b = (b << 2) | (bitVal & 0x03)
				}
				rawFramebuffer = append(rawFramebuffer, b)
			}
		}
	} else if pmodeNum == 4 {
		// 2 Colors, 1 bit per pixel, 8 pixels per byte
		for y := 0; y < hwHeight; y++ {
			for x := 0; x < hwWidth; x += 8 {
				var b byte
				for i := 0; i < 8; i++ {
					c := getClosestColor(img.At(x+i, y))
					bitVal := activeColorMap[c]
					b = (b << 1) | (bitVal & 0x01)
				}
				rawFramebuffer = append(rawFramebuffer, b)
			}
		}
	}

	// Compress the framebuffer
	compressedFramebuffer := compressRLE(rawFramebuffer)

	// Log successful identification and compression stats to stderr
	fmt.Fprintf(os.Stderr, "Validated: %s (Raw: %d bytes, Compressed: %d bytes)\n",
		modeStr, len(rawFramebuffer), len(compressedFramebuffer))

	// Output the C99 Initializer to stdout
	fmt.Printf("{ %d, %d, %d, %d, %d, {\n",
		pmodeNum, colorSetNum, hwWidth, hwHeight, len(compressedFramebuffer))

	for i, b := range compressedFramebuffer {
		if i%8 == 0 {
			fmt.Print("  ")
		}
		fmt.Printf("0x%02X,", b)

		if i%8 == 7 || i == len(compressedFramebuffer)-1 {
			fmt.Println()
		} else {
			fmt.Print(" ")
		}
	}
	fmt.Println("} }")
}

package main

// https://gemini.google.com/share/d7d1e4abdcb4

import (
	"fmt"
	"io"
	"os"
)

func main() {
	// Read all binary data from Standard Input into memory
	data, err := io.ReadAll(os.Stdin)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error reading from stdin: %v\n", err)
		os.Exit(1)
	}

	// Reverse the byte slice in place
	left := 0
	right := len(data) - 1
	for left < right {
		data[left], data[right] = data[right], data[left]
		left++
		right--
	}

	// Write the reversed bytes to Standard Output
	_, err = os.Stdout.Write(data)
	if err != nil {
		fmt.Fprintf(os.Stderr, "Error writing to stdout: %v\n", err)
		os.Exit(1)
	}
}

import os

def generate_large_file(filename, target_mb=600):
    target_size = target_mb * 1024 * 1024
    chunk_size = 1024 * 1024  # 1 MB per write
    written = 0

    with open(filename, "wb") as f:  # write in binary
        while written < target_size:
            f.write(os.urandom(chunk_size))  # fast random bytes
            written += chunk_size

    print(f"File '{filename}' created with size ~{written/1024/1024:.2f} MB")

# Example usage:
generate_large_file("testfile.bin", target_mb=600)

import subprocess
import signal
import time


def run_shell_command(command):
    """
    Runs a command using the compiled shell program and captures its output.
    """
    # Constructing the full command to run with the shell program
    full_command = f'echo "{command}" | ./shell'

    # Using subprocess to run the command and capture the output
    result = subprocess.run(full_command, shell=True, capture_output=True, text=True)

    return result.stdout.strip()


def run_shell_and_send_signal(signal_type, wait_time=2):
    """
    Runs the shell program, sends a specified signal after a wait period, and captures the response.
    """
    # Start the shell in a subprocess
    shell_process = subprocess.Popen(['./shell'], stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    # Wait for a moment to let the shell start and run
    time.sleep(wait_time)

    
    # Send the specified signal to the shell process
    shell_process.send_signal(signal_type)

    # Wait for the shell to respond to the signal
    time.sleep(wait_time)

    # Capture the output and terminate the process
    output, errors = shell_process.communicate()

    return output.decode().strip(), errors.decode().strip(), shell_process.returncode


def test_fg_bg_commands():
    """
    Tests the functionality of fg and bg commands in the shell.
    This function starts a long-running process in the background,
    then attempts to bring it to the foreground and back to the background.
    """
    # Start the shell in a subprocess and run a command in the background
    shell_process = subprocess.Popen(['./shell'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                     text=True)

    # Start a sleep command in the background
    shell_process.stdin.write('sleep 3 &\n')
    shell_process.stdin.flush()

    # Simulate waiting for a bit to let the command start in the background
    time.sleep(1)

    # Attempt to bring the command to the foreground
    shell_process.send_signal(subprocess.signal.SIGSTOP)

    # Simulate waiting for a bit to observe the behavior
    time.sleep(1)

    # Then send it back to the background
    shell_process.stdin.write('bg\n')
    shell_process.stdin.flush()

    # Wait for a moment and then terminate the shell process
    time.sleep(1)
    shell_process.terminate()
    output, errors = shell_process.communicate()

    return output, errors, shell_process.returncode


if __name__ == '__main__':

    # Test cases
    tests = {
        'echo "hello" | cat': "hello",  # Single pipe test
        'echo "hello world" | grep "hello"': "hello world",  # Multiple pipe test
    }

    # Running the tests
    test_results = {}
    print("Running shell tests...")
    for command, expected_output in tests.items():
        actual_output = run_shell_command(command)
        test_results[command] = (actual_output == expected_output, actual_output)

    if all(result[0] for result in test_results.values()):
        print("All tests passed!")
    else:
        print("Some tests failed:")
        for command, (passed, actual_output) in test_results.items():
            if not passed:
                print(f"Command: {command}")
                print(f"Expected: {tests[command]}")
                print(f"Actual: {actual_output}")
                print()
        exit(1)

    # Testing signal handling for SIGINT (Ctrl+C)
    print("Running SIGINT tests...")
    sigint_test_output, sigint_test_errors, sigint_return_code = run_shell_and_send_signal(signal.SIGINT)

    if sigint_return_code != -2:
        print("SIGINT test failed. Shell process exited with non-zero return code.")
        exit(1)
    else:
        print("SIGINT test passed!")
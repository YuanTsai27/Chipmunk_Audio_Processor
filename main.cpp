#include "AudioProcessor.h"

#include <iostream>
#include <thread>
#include <conio.h>

int main()
{
    AudioProcessor *audioProcessor = new AudioProcessor();

    std::cout << "Starting audio program" << std::endl;

    audioProcessor->start();

    // spawn thread to take in user inputs
    std::thread getKeyThread([&]()
                             {
        char key;

        while (running)
        {
            key = _getch();

            processUserInput(key, audioProcessor);
        } });

    // spawn threads to read audio input and process audio in parallel
    std::thread inputThread([&]()
                            {
        float inputBuffer[BUFFER_SIZE];

        while (running)
        {
            audioProcessor->readAudio(inputBuffer, BUFFER_SIZE);
        } });

    std::thread processingThread([&]()
                                 {
        float outputBuffer[BUFFER_SIZE];

        while (running)
        {
            audioProcessor->processAudio(outputBuffer, BUFFER_SIZE);
        } });

    inputThread.join();
    processingThread.join();
    getKeyThread.join();

    audioProcessor->stop();

    delete audioProcessor;

    std::cout << "Successfully quit program" << std::endl;

    return 0;
}